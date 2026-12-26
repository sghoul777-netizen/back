#pragma once
extern "C" {
void vfdf_prewarm();
void* vfdf_new(int kind);  // 0 DeepFilterNet3, 1 low latency
void vfdf_set(void* model, float attenLimDb, float postFilter);
int vfdf_process(void* model, const float* in480, float* out480);
void vfdf_free(void* model);
}
