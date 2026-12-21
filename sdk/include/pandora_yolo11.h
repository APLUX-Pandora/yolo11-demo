#ifndef PANDORA_YOLO11_H
#define PANDORA_YOLO11_H

#include <stddef.h>
#include <stdint.h>

#include "pandora_runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PY11_API __attribute__((visibility("default")))
#define PY11_VERSION "1.0.0"

/* Largest number of images in one batch call. */
#define PY11_MAX_BATCH 32u

typedef struct py11_model py11_model_t;

enum {
    PY11_OK = 0,
    PY11_INVALID_ARGUMENT = -1,
    PY11_MODEL_ERROR = -2,
    PY11_BACKEND_ERROR = -3,
    PY11_STATE_ERROR = -4,
    PY11_INTERNAL_ERROR = -5
};

/* Pixel layouts accepted by py11_detect. */
typedef enum {
    PY11_FORMAT_RGB = 0,  /* packed uint8 R,G,B; plane 0 only */
    PY11_FORMAT_BGR = 1,  /* packed uint8 B,G,R; plane 0 only */
    PY11_FORMAT_NV12 = 2  /* plane 0 Y, plane 1 interleaved U,V at half resolution; even width and height */
} py11_format_t;

/* YUV to RGB matrix for NV12 input (limited range). Ignored for RGB and BGR. */
typedef enum {
    PY11_COLOR_BT601 = 0,
    PY11_COLOR_BT709 = 1
} py11_color_t;

/* A borrowed image. Strides are in bytes and at least the packed row size. */
typedef struct {
    py11_format_t format;
    py11_color_t color;
    uint32_t width, height;
    const uint8_t *planes[2];
    uint32_t strides[2];
} py11_image_t;

/* One detection in source-image pixels; class_id indexes the model's labels (py11_label). */
typedef struct {
    float x1, y1, x2, y2;
    float score;
    int32_t class_id;
} py11_detection_t;

/* Anchor-free YOLO11 class score. class_id = -1 keeps every class; 0 keeps persons only. */
typedef struct {
    float score_threshold;   /* (0, 1], default 0.25 */
    float iou_threshold;     /* [0, 1], default 0.45; per-class greedy NMS */
    uint32_t max_detections; /* 1..300, default 300 */
    int32_t class_id;        /* -1 or 0..num_classes-1, default -1 */
} py11_params_t;

#define PY11_PARAMS_INIT {0.25f, 0.45f, 300u, -1}

/* How a pre-processed tensor maps back to its source image (filled by py11_preprocess). */
typedef struct {
    float scale;            /* source pixels per model pixel */
    uint32_t width, height; /* source image size, used to clip boxes */
} py11_letterbox_t;

/* Per-image output of a batch call: the caller owns `detections` (room for `capacity`). */
typedef struct {
    py11_detection_t *detections;
    size_t capacity;
    size_t count; /* written by the SDK, descending score */
} py11_result_t;

PY11_API const char *py11_version(void);
/* Thread-local message of the caller's last failed call; empty after a successful call. */
PY11_API const char *py11_last_error(void);
/* Thread-local: milliseconds of the NPU execution (QNN graphExecute) in the caller's last successful detect,
 * detect_batch or infer_batch call, without pre- or post-processing; 0 before the first call and after a failed
 * one. A batch reports its one execution, which ran all of its images. */
PY11_API double py11_last_inference_ms(void);
/* What the opened model expects and returns. Strings are owned by the model and valid until py11_close. */
typedef struct {
    uint32_t input_width, input_height; /* model input in pixels; pre-processed tensors are input_width x input_height x 3 bytes */
    uint32_t num_classes;               /* labels; class ids are 0..num_classes-1 */
    const char *name;                   /* model name from model.json, e.g. "yolo11s" */
    const char *precision;              /* "w8a8" */
    const char *target;                 /* model.json target in use, e.g. "qcs8550/w8a8" */
} py11_model_info_t;

/*
 * Opens a YOLO11 model directory (model.json plus <soc>/<precision>/ files). precision NULL or "" uses the
 * model's default_precision; otherwise "w8a8", "w8a16" or "fp16". The SoC is detected. *out must be NULL.
 * Model load is synchronous. NULL runtime uses model-owned defaults.
 */
PY11_API int py11_open(const char *model_dir, const char *precision, const pandora_runtime_t *runtime,
                       py11_model_t **out);

PY11_API int py11_model_info(const py11_model_t *model, py11_model_info_t *info);
/* Label of class_id from model.json, or NULL when out of range. Owned by the model. */
PY11_API const char *py11_label(const py11_model_t *model, int32_t class_id);

/*
 * Detects objects in one image (py11_detect_batch with n = 1). params may be NULL for the defaults.
 * Up to `capacity` detections are written in descending score order; *count receives the number
 * written. Inputs are borrowed until return. Detect and batch calls on one handle are serialized
 * internally, so several threads may share a handle (each call waits for the previous one).
 */
PY11_API int py11_detect(py11_model_t *model, const py11_image_t *image, const py11_params_t *params,
                           py11_detection_t *detections, size_t capacity, size_t *count);

/*
 * Pre-processing only: letterboxes one image into `tensor` (input_width x input_height x 3 bytes of RGB uint8:
 * the image scaled to fit, at the top-left, the rest black, bilinear resize) and fills `letterbox`. It uses no
 * mutable model state, so any number of threads may call it at the same time, also while inference runs.
 */
PY11_API int py11_preprocess(const py11_model_t *model, const py11_image_t *image,
                               uint8_t *tensor, size_t tensor_bytes, py11_letterbox_t *letterbox);

/*
 * Inference only: `tensors` holds n (1..PY11_MAX_BATCH) pre-processed RGB inputs back to back
 * (n x input_width x input_height x 3 bytes). They are converted to the model's input type and normalization
 * (model.json), run in one QNN execution (batch multiplier on the batch-1 graph), then each output is decoded
 * with letterboxes[i]. results[i] receives the detections for tensor i.
 */
PY11_API int py11_infer_batch(py11_model_t *model, const uint8_t *tensors, size_t n,
                                const py11_letterbox_t *letterboxes, const py11_params_t *params,
                                py11_result_t *results);

/*
 * Pre-processing and inference for n images (1..PY11_MAX_BATCH). The images are pre-processed in
 * parallel on the Runtime CPUs, then run as one batch. Images may differ in size and format.
 */
PY11_API int py11_detect_batch(py11_model_t *model, const py11_image_t *images, size_t n,
                                 const py11_params_t *params, py11_result_t *results);

/* Raw output tensor element type (for split preproc -> infer -> post pipelines). */
typedef enum {
    PY11_DTYPE_U8 = 0,
    PY11_DTYPE_U16 = 1,
    PY11_DTYPE_F16 = 2,
    PY11_DTYPE_F32 = 3
} py11_dtype_t;

/* Raw QNN output tensor layout and fixed-point quantization parameters. */
typedef struct {
    py11_dtype_t boxes_dtype;
    float boxes_scale;
    int32_t boxes_offset;
    py11_dtype_t scores_dtype;
    float scores_scale;
    int32_t scores_offset;
    uint32_t anchors;
    uint32_t num_classes;
    size_t boxes_bytes;  /* bytes per image for boxes [4, anchors] */
    size_t scores_bytes; /* bytes per image for scores [num_classes, anchors] */
    size_t output_bytes; /* boxes_bytes + scores_bytes per image */
} py11_output_info_t;

PY11_API int py11_output_info(const py11_model_t *model, py11_output_info_t *info);

/*
 * Raw NPU batch execution only (without post-process decoding): `tensors` holds n (1..PY11_MAX_BATCH)
 * pre-processed RGB inputs back to back (n x input_width x input_height x 3 bytes), and `raw_outputs`
 * receives n x output_bytes of raw QNN output tensors. Updates py11_last_inference_ms().
 */
PY11_API int py11_execute_raw(py11_model_t *model, const uint8_t *tensors, size_t n,
                              uint8_t *raw_outputs, size_t raw_outputs_bytes);

/*
 * A handle belongs to its opening process. Close consumes a same-process handle even if backend
 * teardown returns an error. NULL and *model == NULL are safe to close. No call may be in progress.
 */
PY11_API int py11_close(py11_model_t **model);

#ifdef __cplusplus
}
#endif

#endif
