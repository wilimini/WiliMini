#pragma once

#include <string>

#include "app.hpp"

void ui_init();
void ui_startup_status(const char *message);
void ui_shutdown();
void ui_restore_lcd();
void ui_resume();
void ui_prepare_playback();
void ui_poll_tv_out();
void ui_sync_tv_out();
int ui_tv_out_mode();
bool ui_tv_aspect_43();
void ui_set_tv_scale(int scaleX, int scaleY);
void ui_calibrate_tv_screen(pspapp::App& app);
void ui_dialog_frame();
void ui_dialog_present();
void ui_render(const pspapp::App& app);
bool ui_is_animating();
void ui_notify_input();
void ui_comment_move(pspapp::App& app, int direction);
void ui_scroll_browse(pspapp::App& app, int direction);
void ui_scroll_document(pspapp::App& app, int direction);
std::string ui_input_text(const std::string& title, const std::string& initial, bool* confirmed = nullptr);
