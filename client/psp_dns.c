/* The firmware resolver can block its caller indefinitely when the WLAN link
 * changes state. Resolve through a bounded UDP query instead; curl's timeouts
 * cannot interrupt a synchronous gethostbyname() stuck inside sceNet. */
#include "dns_packet.h"
#include "bilibili.h"
#include <pspkernel.h>
#include <pspnet_inet.h>
#include <pspnet_apctl.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <stdio.h>
#include <string.h>
/* Several curl handles may resolve at once (video/audio startup). Give every
 * lookup its own hostent from a small ring instead of one shared static. Curl
 * copies the answer into its own address list before the caller's next lookup,
 * so a slot only has to outlive the return; the ring just keeps concurrent
 * callers from sharing storage. */
#define DNS_RESULT_SLOTS 8
#define DNS_MAX_SERVERS 4
#define DNS_QUERY_TIMEOUT_US 1200000
typedef struct {
    struct hostent entry;
    char name[254];
    uint32_t address;
    char *addresses[2];
} DnsResult;
static DnsResult dns_results[DNS_RESULT_SLOTS];
static unsigned dns_next_result;
static SceUID dns_lock=-1;
static uint32_t dns_last_good;
static uint32_t dns_last_primary;

void psp_dns_init(void){
    if(dns_lock<0)dns_lock=sceKernelCreateSema("bili_dns",0,1,1,NULL);
}
void psp_dns_shutdown(void){
    dns_last_good=0;
    dns_last_primary=0;
    if(dns_lock>=0){sceKernelDeleteSema(dns_lock);dns_lock=-1;}
}
static DnsResult *dns_claim_result(void){
    /* Without the lock (before network_init) only one thread can exist here. */
    if(dns_lock>=0)sceKernelWaitSema(dns_lock,1,NULL);
    DnsResult *result=&dns_results[dns_next_result++%DNS_RESULT_SLOTS];
    if(dns_lock>=0)sceKernelSignalSema(dns_lock,1);
    return result;
}
static uint32_t parse_ipv4(const char *text){
    struct in_addr addr;
    if(!text || !text[0] || inet_aton(text,&addr)!=1)return 0;
    return addr.s_addr;
}
static void append_server(uint32_t *servers,size_t *count,size_t cap,uint32_t ip){
    if(!ip || *count>=cap)return;
    for(size_t i=0;i<*count;i++){
        if(servers[i]==ip)return;
    }
    servers[(*count)++]=ip;
}
static size_t collect_dns_servers(uint32_t *servers,size_t cap){
    SceNetApctlInfo info;
    uint32_t primary=0,secondary=0;
    if(sceNetApctlGetInfo(PSP_NET_APCTL_INFO_PRIMDNS,&info)>=0)
        primary=parse_ipv4(info.primaryDns);
    if(sceNetApctlGetInfo(PSP_NET_APCTL_INFO_SECDNS,&info)>=0)
        secondary=parse_ipv4(info.secondaryDns);

    uint32_t sticky=0;
    if(dns_lock>=0)sceKernelWaitSema(dns_lock,1,NULL);
    if(primary && dns_last_primary && primary!=dns_last_primary)
        dns_last_good=0; /* Wi-Fi / DHCP DNS changed: re-probe primary first. */
    if(primary)dns_last_primary=primary;
    sticky=dns_last_good;
    if(dns_lock>=0)sceKernelSignalSema(dns_lock,1);

    size_t count=0;
    append_server(servers,&count,cap,sticky);
    append_server(servers,&count,cap,primary);
    append_server(servers,&count,cap,secondary);
    append_server(servers,&count,cap,parse_ipv4("8.8.8.8"));
    return count;
}
static void record_good_dns(uint32_t server_ip){
    if(dns_lock>=0)sceKernelWaitSema(dns_lock,1,NULL);
    dns_last_good=server_ip;
    if(dns_lock>=0)sceKernelSignalSema(dns_lock,1);
}
static void clear_good_dns_if(uint32_t server_ip){
    if(dns_lock>=0)sceKernelWaitSema(dns_lock,1,NULL);
    if(dns_last_good==server_ip)dns_last_good=0;
    if(dns_lock>=0)sceKernelSignalSema(dns_lock,1);
}
static uint32_t query_dns_server(uint32_t server_ip,const unsigned char *query,int length){
    struct sockaddr_in dest={0};
    dest.sin_len=sizeof(dest);dest.sin_family=AF_INET;dest.sin_port=htons(53);
    dest.sin_addr.s_addr=server_ip;
    int fd=sceNetInetSocket(AF_INET,SOCK_DGRAM,0);
    if(fd<0)return 0;
    unsigned timeout=250000;
    uint32_t ip=0;
    unsigned char reply[1500];
    if(sceNetInetSetsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout))>=0 &&
       sceNetInetSetsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof(timeout))>=0 &&
       sceNetInetConnect(fd,(struct sockaddr*)&dest,sizeof(dest))>=0 &&
       sceNetInetSend(fd,query,length,0)==(size_t)length){
        SceInt64 deadline=sceKernelGetSystemTimeWide()+DNS_QUERY_TIMEOUT_US;
        while(!transfer_cancel && sceKernelGetSystemTimeWide()<deadline){
            SceNetInetPollfd wait={.fd=fd,.events=SCE_NET_INET_POLLIN};
            int ready=sceNetInetPoll(&wait,1,100);
            if(ready<=0)continue;
            if(wait.revents&(SCE_NET_INET_POLLERR|SCE_NET_INET_POLLHUP|SCE_NET_INET_POLLNVAL))break;
            int bytes=(int)sceNetInetRecv(fd,reply,sizeof(reply),0);
            if(bytes>0 && dns_answer_ipv4(reply,(size_t)bytes,query,(size_t)length,&ip)==0)break;
        }
    }
    sceNetInetClose(fd);
    return ip;
}

struct hostent *__wrap_gethostbyname(const char *host){
    if(transfer_cancel)return NULL;
    uint32_t servers[DNS_MAX_SERVERS];
    size_t server_count=collect_dns_servers(servers,DNS_MAX_SERVERS);
    if(!server_count){h_errno=HOST_NOT_FOUND;return NULL;}

    unsigned char query[272];
    int length=dns_query_build(host,sceKernelGetSystemTimeLow(),query,sizeof(query));
    if(length<0)return NULL;

    uint32_t ip=0;
    for(size_t i=0;i<server_count && !transfer_cancel;i++){
        ip=query_dns_server(servers[i],query,length);
        if(ip){record_good_dns(servers[i]);break;}
        clear_good_dns_if(servers[i]);
    }
    /* One extra retry on the top two candidates in case of transient 802.11b UDP loss. */
    if(!ip && !transfer_cancel){
        size_t retries=server_count<2?server_count:2;
        for(size_t i=0;i<retries && !transfer_cancel;i++){
            ip=query_dns_server(servers[i],query,length);
            if(ip){record_good_dns(servers[i]);break;}
        }
    }
    if(!ip){h_errno=HOST_NOT_FOUND;return NULL;}
    /* curl is built with a synchronous resolver and copies the answer right
     * away. Match libc's hostent lifetime without heap allocations. */
    DnsResult *result=dns_claim_result();
    snprintf(result->name,sizeof(result->name),"%s",host);result->address=ip;
    result->addresses[0]=(char*)&result->address;result->addresses[1]=NULL;
    memset(&result->entry,0,sizeof(result->entry));
    result->entry.h_name=result->name;result->entry.h_addrtype=AF_INET;
    result->entry.h_length=4;result->entry.h_addr_list=result->addresses;
    result->entry.h_addr=(char*)&result->address;
    return &result->entry;
}
