// Estensioni OpenXR piu' recenti degli header inclusi (1.0.9): solo quello che PALMO usa.
// Valori e campi dal registro Khronos (XR_FB_passthrough, XR_FB_display_refresh_rate, XR_KHR_loader_init).
#pragma once
#include <openxr/openxr.h>

#define PALMO_EXT_PASSTHROUGH "XR_FB_passthrough"
#define PALMO_EXT_REFRESH "XR_FB_display_refresh_rate"
#define PALMO_EXT_HAND_SOURCE "XR_EXT_hand_tracking_data_source"

#ifndef XR_EXT_hand_tracking_data_source
#define XR_EXT_hand_tracking_data_source 1
constexpr XrStructureType XR_TYPE_HAND_TRACKING_DATA_SOURCE_INFO_EXT = (XrStructureType)1000428000;
typedef enum XrHandTrackingDataSourceEXT { XR_HAND_TRACKING_DATA_SOURCE_UNOBSTRUCTED_EXT = 1, XR_HAND_TRACKING_DATA_SOURCE_CONTROLLER_EXT = 2, XR_HAND_TRACKING_DATA_SOURCE_MAX_ENUM_EXT = 0x7FFFFFFF } XrHandTrackingDataSourceEXT;
typedef struct XrHandTrackingDataSourceInfoEXT { XrStructureType type; const void* next; uint32_t requestedDataSourceCount; XrHandTrackingDataSourceEXT* requestedDataSources; } XrHandTrackingDataSourceInfoEXT;
#endif

#ifndef XR_FB_passthrough
#define XR_FB_passthrough 1
XR_DEFINE_HANDLE(XrPassthroughFB)
XR_DEFINE_HANDLE(XrPassthroughLayerFB)
constexpr XrStructureType XR_TYPE_SYSTEM_PASSTHROUGH_PROPERTIES_FB = (XrStructureType)1000118000;
constexpr XrStructureType XR_TYPE_PASSTHROUGH_CREATE_INFO_FB = (XrStructureType)1000118001;
constexpr XrStructureType XR_TYPE_PASSTHROUGH_LAYER_CREATE_INFO_FB = (XrStructureType)1000118002;
constexpr XrStructureType XR_TYPE_COMPOSITION_LAYER_PASSTHROUGH_FB = (XrStructureType)1000118003;
typedef XrFlags64 XrPassthroughFlagsFB;
typedef enum XrPassthroughLayerPurposeFB { XR_PASSTHROUGH_LAYER_PURPOSE_RECONSTRUCTION_FB = 0, XR_PASSTHROUGH_LAYER_PURPOSE_MAX_ENUM_FB = 0x7FFFFFFF } XrPassthroughLayerPurposeFB;
typedef struct XrSystemPassthroughPropertiesFB { XrStructureType type; const void* next; XrBool32 supportsPassthrough; } XrSystemPassthroughPropertiesFB;
typedef struct XrPassthroughCreateInfoFB { XrStructureType type; const void* next; XrPassthroughFlagsFB flags; } XrPassthroughCreateInfoFB;
typedef struct XrPassthroughLayerCreateInfoFB { XrStructureType type; const void* next; XrPassthroughFB passthrough; XrPassthroughFlagsFB flags; XrPassthroughLayerPurposeFB purpose; } XrPassthroughLayerCreateInfoFB;
typedef struct XrCompositionLayerPassthroughFB { XrStructureType type; const void* next; XrCompositionLayerFlags flags; XrSpace space; XrPassthroughLayerFB layerHandle; } XrCompositionLayerPassthroughFB;
typedef XrResult(XRAPI_PTR* PFN_xrCreatePassthroughFB)(XrSession, const XrPassthroughCreateInfoFB*, XrPassthroughFB*);
typedef XrResult(XRAPI_PTR* PFN_xrDestroyPassthroughFB)(XrPassthroughFB);
typedef XrResult(XRAPI_PTR* PFN_xrPassthroughStartFB)(XrPassthroughFB);
typedef XrResult(XRAPI_PTR* PFN_xrPassthroughPauseFB)(XrPassthroughFB);
typedef XrResult(XRAPI_PTR* PFN_xrCreatePassthroughLayerFB)(XrSession, const XrPassthroughLayerCreateInfoFB*, XrPassthroughLayerFB*);
typedef XrResult(XRAPI_PTR* PFN_xrDestroyPassthroughLayerFB)(XrPassthroughLayerFB);
typedef XrResult(XRAPI_PTR* PFN_xrPassthroughLayerPauseFB)(XrPassthroughLayerFB);
typedef XrResult(XRAPI_PTR* PFN_xrPassthroughLayerResumeFB)(XrPassthroughLayerFB);
#endif

#ifndef XR_FB_display_refresh_rate
#define XR_FB_display_refresh_rate 1
typedef XrResult(XRAPI_PTR* PFN_xrEnumerateDisplayRefreshRatesFB)(XrSession, uint32_t, uint32_t*, float*);
typedef XrResult(XRAPI_PTR* PFN_xrRequestDisplayRefreshRateFB)(XrSession, float);
typedef XrResult(XRAPI_PTR* PFN_xrGetDisplayRefreshRateFB)(XrSession, float*);
constexpr XrStructureType XR_TYPE_EVENT_DATA_DISPLAY_REFRESH_RATE_CHANGED_FB = (XrStructureType)1000101000;
typedef struct XrEventDataDisplayRefreshRateChangedFB { XrStructureType type; const void* next; float fromDisplayRefreshRate; float toDisplayRefreshRate; } XrEventDataDisplayRefreshRateChangedFB;
#endif

#ifndef XR_KHR_loader_init
#define XR_KHR_loader_init 1
constexpr XrStructureType XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR = (XrStructureType)1000089000;
typedef struct XrLoaderInitInfoBaseHeaderKHR { XrStructureType type; const void* next; } XrLoaderInitInfoBaseHeaderKHR;
typedef struct XrLoaderInitInfoAndroidKHR { XrStructureType type; const void* next; void* applicationVM; void* applicationContext; } XrLoaderInitInfoAndroidKHR;
typedef XrResult(XRAPI_PTR* PFN_xrInitializeLoaderKHR)(const XrLoaderInitInfoBaseHeaderKHR*);
#endif
