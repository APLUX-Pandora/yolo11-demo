# C ABI

`sdk/include/pandora_yolo11.h` · `sdk/lib/libpandora_yolo11.so` · Run YOLO11 (any size, precision, input size and classes) on a Qualcomm NPU to detect objects in images, one at a time or in batches.

## Build and link

First install the Runtime wheel as described in [SDK installation](../sdk/README.md#install). It provides the shared Runtime library.

From the Demo root, compile against the shipped header and library; the library carries its QNN runtime:

```bash
runtime_dir=$(python -c "import pathlib,pandora_runtime; print(pathlib.Path(pandora_runtime.__file__).parent)")
cc -std=c99 -I sdk/include your_app.c -L sdk/lib -L"$runtime_dir" -Wl,--no-as-needed -l:libpandora_runtime.so.5 -Wl,--as-needed -Wl,-rpath,"$runtime_dir" -lpandora_yolo11 -Wl,-rpath,'$ORIGIN/sdk/lib' -o your_app
```

## Lifecycle

```text
py11_open → py11_model_info / py11_label → py11_detect / py11_detect_batch / py11_preprocess + py11_infer_batch → py11_close
```

Open and detection are synchronous. If opening fails, the empty output handle can be used for a new attempt after addressing the error. Close consumes the model handle even if backend cleanup reports an error.

## Functions

| Function | Purpose | Returns |
| --- | --- | --- |
| `py11_version` | Query the SDK version | Library-owned string |
| `py11_last_error` | Read the last error on this thread | Library-owned string, valid until the next SDK call on this thread |
| `py11_last_inference_ms` | NPU execution time (QNN graph execution only) of this thread's last successful detect or infer call; a batch reports its one execution | Milliseconds; 0 before the first call and after a failed one |
| `py11_open` | Load a model folder (`model.json` plus `<device>/<precision>/` files) in a precision (`NULL` = the model's default) using an optional Runtime | Status |
| `py11_model_info` | Input size, number of classes, model name, precision and target of an open model | Status; the strings belong to the model |
| `py11_label` | Class name for a class id of an open model (0 to `num_classes - 1`) | Model-owned string, or `NULL` |
| `py11_detect` | Detect objects in one image | Status |
| `py11_detect_batch` | Detect objects in 1–`PY11_MAX_BATCH` (32) images: parallel pre-processing, one NPU execution | Status |
| `py11_preprocess` | Letterbox one image into an `input_width × input_height × 3` RGB tensor; thread-safe, usable while inference runs | Status |
| `py11_infer_batch` | Run 1–32 pre-processed tensors (back to back) in one NPU execution and decode them; the SDK converts them to the model's input type and normalization | Status |
| `py11_close` | Close the model and clear its handle | Status |

Images (`py11_image_t`) are packed RGB or BGR, or NV12 with a BT.601 or BT.709 limited-range matrix, with explicit strides. `py11_params_t` (start from `PY11_PARAMS_INIT`) sets the score and IoU thresholds, the box limit and an optional single class (`-1` or a class id of the model). Each image's detections go to a caller-owned `py11_detection_t` array (`py11_result_t` in batches), in source pixels and descending score order.

## Error codes

| Code | Meaning | What the caller should do |
| --- | --- | --- |
| `PY11_OK` | Success | Use the outputs |
| `PY11_INVALID_ARGUMENT` | Invalid image, parameter, batch size or buffer | Check parameters and capacities |
| `PY11_MODEL_ERROR` | `model.json`, missing precision for this device, model file or authorization error | Read the error: it names what is missing; check device activation |
| `PY11_BACKEND_ERROR` | QNN rejected an operation | Read the error and check the device configuration |
| `PY11_STATE_ERROR` | Wrong process or invalid Runtime state | Create the model in the calling process |
| `PY11_INTERNAL_ERROR` | Internal failure | Read the error before retrying |

## Threads and ownership

Detection calls on one model are serialized internally, so several threads may share a handle; each call waits for the previous one. Do not close a model while a call is in progress. Use model handles only in the process that opened them. The caller owns all images and output arrays and keeps them alive until the call returns. Passing a null Runtime uses the default settings.

## Example

```c
#include "pandora_yolo11.h"
#include <stdio.h>

int detect_rgb(const uint8_t *rgb, uint32_t width, uint32_t height) {
    py11_model_t *model = NULL;
    if (py11_open("models/yolo11s", "w8a8", NULL, &model) != PY11_OK) {  /* size, precision, default Runtime */
        fprintf(stderr, "open: %s\n", py11_last_error());
        return 1;
    }
    py11_image_t image = {PY11_FORMAT_RGB, PY11_COLOR_BT601, width, height, {rgb, NULL}, {3 * width, 0}};
    py11_params_t params = PY11_PARAMS_INIT;
    py11_detection_t found[300];
    size_t count = 0;
    int status = py11_detect(model, &image, &params, found, 300, &count);
    for (size_t i = 0; status == PY11_OK && i < count; ++i)
        printf("%s %.2f [%.0f %.0f %.0f %.0f]\n", py11_label(model, found[i].class_id), found[i].score,
               found[i].x1, found[i].y1, found[i].x2, found[i].y2);
    py11_close(&model);
    return status == PY11_OK ? 0 : 1;
}
```
