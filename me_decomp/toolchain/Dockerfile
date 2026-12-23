FROM ubuntu:16.04

ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    bison \
    flex \
    curl \
    ca-certificates \
    bzip2 \
    gzip \
    patch \
    texinfo \
    && rm -rf /var/lib/apt/lists/*

ENV PSPDEV=/usr/local/pspdev
ENV PATH="${PSPDEV}/bin:${PATH}"

WORKDIR /tmp/build
COPY binutils-2.16.1-PSP.patch gcc-4.1.0-PSP.patch /tmp/build/

# Build binutils-2.16.1 for target=psp (Allegrex)
RUN curl -fsSL https://ftp.gnu.org/gnu/binutils/binutils-2.16.1a.tar.bz2 | tar -xjf - && \
    cd binutils-2.16.1 && \
    patch -p1 < /tmp/build/binutils-2.16.1-PSP.patch && \
    mkdir build-psp && cd build-psp && \
    CC="gcc -std=gnu89 -Wno-error -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0" MAKEINFO=true ../configure \
      --prefix="${PSPDEV}" \
      --build=x86_64-linux-gnu \
      --host=x86_64-linux-gnu \
      --target=psp \
      --disable-nls \
      --disable-werror \
      --disable-gprof && \
    make -j"$(nproc)" all-gas all-ld all-binutils MAKEINFO=true && \
    make install-gas install-ld install-binutils MAKEINFO=true && \
    cd /tmp/build && rm -rf binutils-2.16.1

# Build gcc-4.1.0 (C + C++ compilers, freestanding) for target=psp (Allegrex)
RUN curl -fsSL https://ftp.gnu.org/gnu/gcc/gcc-4.1.0/gcc-core-4.1.0.tar.bz2 | tar -xjf - && \
    curl -fsSL https://ftp.gnu.org/gnu/gcc/gcc-4.1.0/gcc-g++-4.1.0.tar.bz2 | tar -xjf - && \
    cd gcc-4.1.0 && \
    patch -p1 < /tmp/build/gcc-4.1.0-PSP.patch && \
    mkdir build-psp && cd build-psp && \
    CC="gcc -std=gnu89 -Wno-error -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0" MAKEINFO=true ../configure \
      --prefix="${PSPDEV}" \
      --build=x86_64-linux-gnu \
      --host=x86_64-linux-gnu \
      --target=psp \
      --enable-languages=c,c++ \
      --without-headers \
      --with-newlib \
      --disable-libssp \
      --disable-nls \
      --disable-shared \
      --disable-threads \
      --disable-libmudflap \
      --disable-libgomp && \
    make -j"$(nproc)" all-gcc MAKEINFO=true && \
    make install-gcc MAKEINFO=true && \
    cd /tmp/build && rm -rf gcc-4.1.0 *.patch

WORKDIR /work
CMD ["psp-gcc", "--version"]
