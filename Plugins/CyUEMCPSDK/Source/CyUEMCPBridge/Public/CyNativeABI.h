#pragma once
#ifndef CY_UNREAL_NATIVE_ABI_V1_INCLUDED
#define CY_UNREAL_NATIVE_ABI_V1_INCLUDED
/* Versioned C boundary: no STL, Unreal, ImGui, allocator or exception ABI crosses DLLs. */
#include <stdint.h>
#ifdef CYUE_NATIVE_BUILD
#ifdef _WIN32
#define CYUE_NATIVE_API __declspec(dllexport)
#else
#define CYUE_NATIVE_API __attribute__((visibility("default")))
#endif
#else
#define CYUE_NATIVE_API
#endif
#ifdef __cplusplus
extern "C" {
#endif
typedef int (*CyNativeCancelled)(void*);
typedef int (*CyNativeInvoke)(void*, const char* operation, const char* parameters,
    const char* workspace, const char* request_id, CyNativeCancelled, void*, char* output, uint32_t capacity);
typedef void (*CyNativeTexture)(void*, uint64_t id, int width, int height, const unsigned char* rgba);
/* Host-owned brush, only emitted when the view opts in with "plugin_icon". */
#define CY_NATIVE_PLUGIN_ICON_TEXTURE (UINT64_MAX - 1)
typedef struct CyNativeVertex { float x, y, u, v; uint32_t rgba; } CyNativeVertex;
typedef struct CyNativeDraw {
    const CyNativeVertex* vertices; uint32_t vertex_count;
    const uint32_t* indices; uint32_t index_count;
    uint64_t texture; float clip_left, clip_top, clip_right, clip_bottom;
} CyNativeDraw;
typedef void (*CyNativeDrawSink)(void*, const CyNativeDraw*);
typedef struct CyNativeHost {
    uint32_t size, abi_version;
    void* user;
    CyNativeInvoke invoke;
} CyNativeHost;
/* All JSON results are allocated/freed by this library. Errors have an error object. */
CYUE_NATIVE_API uint32_t cyue_abi_version(void);
CYUE_NATIVE_API void* cyue_service_create(const char* config, const CyNativeHost*, char** error);
CYUE_NATIVE_API void cyue_service_destroy(void*);
CYUE_NATIVE_API char* cyue_service_command(void*, const char* json);
CYUE_NATIVE_API void cyue_string_free(char*);
CYUE_NATIVE_API void* cyue_view_create(void*, const char* context, char** error);
CYUE_NATIVE_API void cyue_view_destroy(void*);
CYUE_NATIVE_API char* cyue_view_command(void*, const char* json);
CYUE_NATIVE_API void cyue_view_input(void*, const char* json);
CYUE_NATIVE_API void cyue_view_frame(void*, float width, float height, float dt,
    CyNativeTexture, CyNativeDrawSink, void* user);
#ifdef __cplusplus
}
#endif
#endif // CY_UNREAL_NATIVE_ABI_V1_INCLUDED
