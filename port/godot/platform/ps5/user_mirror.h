#pragma once
bool user_mirror_start(const char *p_work, const char *p_store, const char *p_saves); // false: work in the folder itself
void user_mirror_finish();
void user_mirror_thread();
