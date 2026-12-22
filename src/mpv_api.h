#pragma once

#include <cstdint>
#include <string>
#include <windows.h>

// Minimal C ABI definitions for libmpv-2.dll (client.h + render.h + render_gl.h)
// Loaded dynamically via LoadLibraryW so no import .lib is required on Windows.

extern "C" {

struct mpv_handle;
struct mpv_render_context;

typedef enum mpv_format {
    MPV_FORMAT_NONE = 0,
    MPV_FORMAT_STRING = 1,
    MPV_FORMAT_OSD_STRING = 2,
    MPV_FORMAT_FLAG = 3,
    MPV_FORMAT_INT64 = 4,
    MPV_FORMAT_DOUBLE = 5
} mpv_format;

typedef enum mpv_event_id {
    MPV_EVENT_NONE = 0,
    MPV_EVENT_SHUTDOWN = 1,
    MPV_EVENT_LOG_MESSAGE = 2,
    MPV_EVENT_FILE_LOADED = 8,
    MPV_EVENT_PROPERTY_CHANGE = 22
} mpv_event_id;

typedef struct mpv_event {
    mpv_event_id event_id;
    int error;
    uint64_t reply_userdata;
    void* data;
} mpv_event;

typedef struct mpv_event_log_message {
    const char* prefix;
    const char* level;
    const char* text;
    int log_level;
} mpv_event_log_message;

typedef struct mpv_event_property {
    const char* name;
    mpv_format format;
    void* data;
} mpv_event_property;

typedef enum mpv_render_param_type {
    MPV_RENDER_PARAM_INVALID = 0,
    MPV_RENDER_PARAM_API_TYPE = 1,
    MPV_RENDER_PARAM_OPENGL_INIT_PARAMS = 2,
    MPV_RENDER_PARAM_OPENGL_FBO = 3,
    MPV_RENDER_PARAM_FLIP_Y = 4,
    MPV_RENDER_PARAM_BLOCK_FOR_TARGET_TIME = 12
} mpv_render_param_type;

typedef struct mpv_render_param {
    mpv_render_param_type type;
    void* data;
} mpv_render_param;

typedef struct mpv_opengl_init_params {
    void* (*get_proc_address)(void* ctx, const char* name);
    void* get_proc_address_ctx;
} mpv_opengl_init_params;

typedef struct mpv_opengl_fbo {
    int fbo;
    int w;
    int h;
    int internal_format;
} mpv_opengl_fbo;

typedef void (*mpv_render_update_fn)(void* cb_ctx);

#define MPV_RENDER_API_TYPE_OPENGL "opengl"

} // extern "C"

struct MpvApi {
    HMODULE module = nullptr;

    mpv_handle* (*create)() = nullptr;
    int (*initialize)(mpv_handle*) = nullptr;
    void (*terminate_destroy)(mpv_handle*) = nullptr;
    int (*set_option_string)(mpv_handle*, const char*, const char*) = nullptr;
    int (*request_log_messages)(mpv_handle*, const char*) = nullptr;
    mpv_event* (*wait_event)(mpv_handle*, double) = nullptr;
    int (*command)(mpv_handle*, const char**) = nullptr;
    int (*command_async)(mpv_handle*, uint64_t, const char**) = nullptr;
    int (*get_property)(mpv_handle*, const char*, mpv_format, void*) = nullptr;
    int (*set_property)(mpv_handle*, const char*, mpv_format, void*) = nullptr;
    int (*set_property_async)(mpv_handle*, uint64_t, const char*, mpv_format, void*) = nullptr;
    int (*observe_property)(mpv_handle*, uint64_t, const char*, mpv_format) = nullptr;
    int (*render_context_create)(mpv_render_context**, mpv_handle*, mpv_render_param*) = nullptr;
    void (*render_context_set_update_callback)(mpv_render_context*, mpv_render_update_fn, void*) = nullptr;
    int (*render_context_render)(mpv_render_context*, mpv_render_param*) = nullptr;
    void (*render_context_report_swap)(mpv_render_context*) = nullptr;
    void (*render_context_free)(mpv_render_context*) = nullptr;
    uint64_t (*render_context_update)(mpv_render_context*) = nullptr;

    static MpvApi& instance() {
        static MpvApi api;
        return api;
    }

    bool load(const wchar_t* hintDir = nullptr) {
        if (module) return true;
        const wchar_t* names[] = { L"libmpv-2.dll", L"mpv-2.dll" };
        if (hintDir && hintDir[0] != L'\0') {
            std::wstring dir(hintDir);
            for (const wchar_t* n : names) {
                std::wstring full = dir + L"\\" + n;
                module = LoadLibraryW(full.c_str());
                if (module) break;
            }
        }
        if (!module) {
            for (const wchar_t* n : names) {
                module = LoadLibraryW(n);
                if (module) break;
            }
        }
        if (!module) return false;

        auto loadSym = [this](auto& fn, const char* name) -> bool {
            fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(GetProcAddress(module, name));
            return fn != nullptr;
        };

        bool ok = true;
        ok &= loadSym(create, "mpv_create");
        ok &= loadSym(initialize, "mpv_initialize");
        ok &= loadSym(terminate_destroy, "mpv_terminate_destroy");
        ok &= loadSym(set_option_string, "mpv_set_option_string");
        ok &= loadSym(request_log_messages, "mpv_request_log_messages");
        ok &= loadSym(wait_event, "mpv_wait_event");
        ok &= loadSym(command, "mpv_command");
        ok &= loadSym(command_async, "mpv_command_async");
        ok &= loadSym(get_property, "mpv_get_property");
        ok &= loadSym(set_property, "mpv_set_property");
        ok &= loadSym(set_property_async, "mpv_set_property_async");
        ok &= loadSym(observe_property, "mpv_observe_property");
        ok &= loadSym(render_context_create, "mpv_render_context_create");
        ok &= loadSym(render_context_set_update_callback, "mpv_render_context_set_update_callback");
        ok &= loadSym(render_context_render, "mpv_render_context_render");
        loadSym(render_context_report_swap, "mpv_render_context_report_swap");
        ok &= loadSym(render_context_free, "mpv_render_context_free");
        ok &= loadSym(render_context_update, "mpv_render_context_update");
        return ok;
    }
};
