#ifndef PICOXRRUNTIME_PICO_SPATIAL_IMAGE_TRACKING_H
#define PICOXRRUNTIME_PICO_SPATIAL_IMAGE_TRACKING_H

/*
 * XR_PICO_spatial_image_tracking depends on XR_PICO_spatial_sensing and
 * XR_EXT_future. Include this header after openxr.h.
 *
 * XrStructureType, XrObjectType, XrResult and component type values:
 * 1010036000 ~ 1010036999
 */

#if defined(__cplusplus)
extern "C" {
#endif

// XR_PICO_spatial_image_tracking is a preprocessor guard. Do not pass it to API calls.
#define XR_PICO_spatial_image_tracking 1
#define XR_PICO_spatial_image_tracking_SPEC_VERSION 1
#define XR_PICO_SPATIAL_IMAGE_TRACKING_EXTENSION_NAME "XR_PICO_spatial_image_tracking"

XR_DEFINE_HANDLE(XrSpatialImageTrackingDatabasePICO)

static const XrObjectType XR_OBJECT_TYPE_SPATIAL_IMAGE_TRACKING_DATABASE_PICO =
    (XrObjectType)1010036000;

static const XrResult XR_ERROR_SPATIAL_IMAGE_FORMAT_UNSUPPORTED_PICO =
    (XrResult)-1010036000;
static const XrResult XR_ERROR_SPATIAL_IMAGE_INVALID_PICO =
    (XrResult)-1010036001;
static const XrResult XR_ERROR_SPATIAL_IMAGE_SIZE_MISSING_PICO =
    (XrResult)-1010036002;

static const XrStructureType XR_TYPE_SYSTEM_SPATIAL_IMAGE_TRACKING_PROPERTIES_PICO =
    (XrStructureType)1010036000;
static const XrStructureType XR_TYPE_SENSE_DATA_PROVIDER_CREATE_INFO_SPATIAL_IMAGE_TRACKING_PICO =
    (XrStructureType)1010036001;
static const XrStructureType XR_TYPE_SPATIAL_REFERENCE_IMAGE_PICO =
    (XrStructureType)1010036002;
static const XrStructureType XR_TYPE_SPATIAL_IMAGE_TRACKING_DATABASE_CREATE_INFO_PICO =
    (XrStructureType)1010036003;
static const XrStructureType XR_TYPE_CREATE_SPATIAL_IMAGE_TRACKING_DATABASE_COMPLETION_PICO =
    (XrStructureType)1010036004;
static const XrStructureType XR_TYPE_SPATIAL_ENTITY_IMAGE_TRACKING_GET_INFO_PICO =
    (XrStructureType)1010036005;
static const XrStructureType XR_TYPE_SPATIAL_ENTITY_COMPONENT_DATA_IMAGE_TRACKING_PICO =
    (XrStructureType)1010036006;

static const XrSpatialEntityComponentTypePICO XR_SPATIAL_ENTITY_COMPONENT_TYPE_IMAGE_TRACKING_PICO =
    (XrSpatialEntityComponentTypePICO)1010036000;

typedef enum XrSpatialImageTrackingModePICO {
    XR_SPATIAL_IMAGE_TRACKING_MODE_RECOGNITION_PICO = 0,
    XR_SPATIAL_IMAGE_TRACKING_MODE_TRACKING_PICO = 1,
    XR_SPATIAL_IMAGE_TRACKING_MODE_MAX_ENUM_PICO = 0x7FFFFFFF
} XrSpatialImageTrackingModePICO;

typedef enum XrSpatialReferenceImageFormatPICO {
    XR_SPATIAL_REFERENCE_IMAGE_FORMAT_RGBA_8888_PICO = 1,
    XR_SPATIAL_REFERENCE_IMAGE_FORMAT_RGB_888_PICO = 2,
    XR_SPATIAL_REFERENCE_IMAGE_FORMAT_YUV_420_888_PICO = 3,
    XR_SPATIAL_REFERENCE_IMAGE_FORMAT_MAX_ENUM_PICO = 0x7FFFFFFF
} XrSpatialReferenceImageFormatPICO;

// XrSystemSpatialImageTrackingPropertiesPICO extends XrSystemProperties.
typedef struct XrSystemSpatialImageTrackingPropertiesPICO {
    XrStructureType       type;
    void* XR_MAY_ALIAS    next;
    XrBool32              supportsSpatialImageTracking;
} XrSystemSpatialImageTrackingPropertiesPICO;

// XrSenseDataProviderCreateInfoSpatialImageTrackingPICO extends
// XrSenseDataProviderCreateInfoBaseHeaderPICO.
typedef struct XrSenseDataProviderCreateInfoSpatialImageTrackingPICO {
    XrStructureType                    type;
    const void* XR_MAY_ALIAS           next;
    XrSpatialImageTrackingModePICO     imageTrackingMode;
} XrSenseDataProviderCreateInfoSpatialImageTrackingPICO;

typedef struct XrSpatialReferenceImagePlanePICO {
    uint32_t          bufferSize;
    const uint8_t*    buffer;
    uint32_t          rowStride;
    uint32_t          pixelStride;
} XrSpatialReferenceImagePlanePICO;

typedef struct XrSpatialImageSizePICO {
    float physicalWidth;
} XrSpatialImageSizePICO;

typedef struct XrSpatialImageStaticOptimizationPICO {
    XrBool32 optimizeForStaticImage;
} XrSpatialImageStaticOptimizationPICO;

typedef struct XrSpatialReferenceImagePICO {
    XrStructureType                             type;
    const void* XR_MAY_ALIAS                    next;
    uint32_t                                    width;
    uint32_t                                    height;
    XrSpatialReferenceImageFormatPICO           format;
    uint32_t                                    planeCount;
    const XrSpatialReferenceImagePlanePICO*     planes;
    XrSpatialImageSizePICO                      imageSize;
    XrSpatialImageStaticOptimizationPICO        staticOptimization;
} XrSpatialReferenceImagePICO;

typedef struct XrSpatialImageTrackingDatabaseCreateInfoPICO {
    XrStructureType                         type;
    const void* XR_MAY_ALIAS                next;
    uint32_t                                spatialReferenceImageCount;
    const XrSpatialReferenceImagePICO*      spatialReferenceImages;
} XrSpatialImageTrackingDatabaseCreateInfoPICO;

// XrCreateSpatialImageTrackingDatabaseCompletionPICO extends
// XrFutureCompletionBaseHeaderEXT.
typedef struct XrCreateSpatialImageTrackingDatabaseCompletionPICO {
    XrStructureType                         type;
    void* XR_MAY_ALIAS                      next;
    XrResult                                futureResult;
    XrSpatialImageTrackingDatabasePICO      database;
} XrCreateSpatialImageTrackingDatabaseCompletionPICO;

// XrSpatialEntityImageTrackingGetInfoPICO extends
// XrSpatialEntityComponentGetInfoBaseHeaderPICO.
typedef struct XrSpatialEntityImageTrackingGetInfoPICO {
    XrStructureType                     type;
    const void* XR_MAY_ALIAS            next;
    XrSpatialEntityIdPICO               entity;
    XrSpatialEntityComponentTypePICO    componentType;
} XrSpatialEntityImageTrackingGetInfoPICO;

typedef struct XrSpatialImageTrackingDataPICO {
    XrSpatialImageTrackingDatabasePICO    imageTrackingDatabase;
    uint32_t                              referenceImageIndex;
} XrSpatialImageTrackingDataPICO;

// XrSpatialEntityComponentDataImageTrackingPICO extends
// XrSpatialEntityComponentDataBaseHeaderPICO.
typedef struct XrSpatialEntityComponentDataImageTrackingPICO {
    XrStructureType                    type;
    void* XR_MAY_ALIAS                 next;
    XrSpatialImageTrackingDataPICO     data;
} XrSpatialEntityComponentDataImageTrackingPICO;

typedef XrResult (XRAPI_PTR *PFN_xrEnumerateSpatialReferenceImageFormatsPICO)(
    XrInstance instance,
    XrSystemId systemId,
    uint32_t formatCapacityInput,
    uint32_t* formatCountOutput,
    XrSpatialReferenceImageFormatPICO* formats);

typedef XrResult (XRAPI_PTR *PFN_xrCreateSpatialImageTrackingDatabaseAsyncPICO)(
    XrSenseDataProviderPICO provider,
    const XrSpatialImageTrackingDatabaseCreateInfoPICO* createInfo,
    XrFutureEXT* future);

typedef XrResult (XRAPI_PTR *PFN_xrCreateSpatialImageTrackingDatabaseCompletePICO)(
    XrSenseDataProviderPICO provider,
    XrFutureEXT future,
    XrCreateSpatialImageTrackingDatabaseCompletionPICO* completion);

typedef XrResult (XRAPI_PTR *PFN_xrDestroySpatialImageTrackingDatabasePICO)(
    XrSpatialImageTrackingDatabasePICO database);

#ifndef XR_NO_PROTOTYPES
#ifdef XR_EXTENSION_PROTOTYPES
XRAPI_ATTR XrResult XRAPI_CALL xrEnumerateSpatialReferenceImageFormatsPICO(
    XrInstance                                  instance,
    XrSystemId                                  systemId,
    uint32_t                                    formatCapacityInput,
    uint32_t*                                   formatCountOutput,
    XrSpatialReferenceImageFormatPICO*          formats);

XRAPI_ATTR XrResult XRAPI_CALL xrCreateSpatialImageTrackingDatabaseAsyncPICO(
    XrSenseDataProviderPICO                     provider,
    const XrSpatialImageTrackingDatabaseCreateInfoPICO* createInfo,
    XrFutureEXT*                                future);

XRAPI_ATTR XrResult XRAPI_CALL xrCreateSpatialImageTrackingDatabaseCompletePICO(
    XrSenseDataProviderPICO                     provider,
    XrFutureEXT                                 future,
    XrCreateSpatialImageTrackingDatabaseCompletionPICO* completion);

XRAPI_ATTR XrResult XRAPI_CALL xrDestroySpatialImageTrackingDatabasePICO(
    XrSpatialImageTrackingDatabasePICO          database);
#endif /* XR_EXTENSION_PROTOTYPES */
#endif /* !XR_NO_PROTOTYPES */

#if defined(__cplusplus)
}
#endif

#endif // PICOXRRUNTIME_PICO_SPATIAL_IMAGE_TRACKING_H
