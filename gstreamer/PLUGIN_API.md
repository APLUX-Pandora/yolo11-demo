# GStreamer plugin API

`gstreamer/plugins/libgstpandorayolo11.so` · elements `pandorayolo11preproc`, `pandorayolo11infer`, `pandorayolo11post` · Split three-stage YOLO11 object detection on the Qualcomm NPU with unified `Pandora::VisionEgl` (QTI Adreno & Mesa Freedreno) zero-copy DMA-BUF NV12 preprocessing for single and multi-stream video pipelines.

Back to the [GStreamer guide](README.md).

## Load the element

```bash
source gstreamer/setup_env.sh
gst-inspect-1.0 pandorayolo11preproc
gst-inspect-1.0 pandorayolo11infer
gst-inspect-1.0 pandorayolo11post
gst-inspect-1.0 pandoraoverlay
```

`pandorayolo11infer` loads the encrypted YOLO11 model when transitioning `NULL -> READY`. If the device has no valid license (`sudo lms check`), the model directory is missing, the target precision is not downloaded, or `device-id` is invalid for the board, `pandorayolo11infer` refuses to start and posts an explicit error on the GStreamer bus.

## Pads and caps

| Element | Pad | Direction | Caps |
| --- | --- | --- | --- |
| `pandorayolo11preproc` | `sink_%u` (request, up to `max-batch`) | sink | `video/x-raw(memory:GBM), format=NV12`; `video/x-raw, format={ NV12, RGB, BGR }` |
| `pandorayolo11preproc` | `src` (always) | src | `application/x-pandora-yolo11-tensor, width=(int)W, height=(int)H, format=(string)RGB` |
| `pandorayolo11infer` | `sink` (always) | sink | `application/x-pandora-yolo11-tensor, width=(int)W, height=(int)H, format=(string)RGB` |
| `pandorayolo11infer` | `src` (always) | src | `application/x-pandora-yolo11-output` |
| `pandorayolo11post` | `sink` (always) | sink | `application/x-pandora-yolo11-output` |
| `pandorayolo11post` | `src_%u` (request) | src | `video/x-raw(memory:GBM), format=NV12`; `video/x-raw, format={ NV12, RGB, BGR }` |

Streams enter `pandorayolo11preproc` on request pads `sink_%u` (stream indices may be non-contiguous; requests beyond `max-batch` are refused) and exit `pandorayolo11post` on matching request pads `src_%u` with the original video buffer and attached detection metadata.

`pandorayolo11preproc` negotiates the model input width and height automatically from downstream `pandorayolo11infer` caps (supporting custom input sizes with zero algorithm properties on `preproc`). On hardware-decoded DMA-BUF `NV12` (QCS8550 `video/x-raw(memory:GBM), format=NV12` or IQ-series V4L2 `GstDmabufMemory`), `pandorayolo11preproc` defaults to unified `pandora-vision` (`Pandora::VisionEgl`) **EGL 1.5 + GLES 3.2 Compute Shader** zero-copy DMA-BUF import across both QTI Adreno and mainline Mesa Freedreno (zero `LD_PRELOAD` required), and automatically falls back to fused `pandora-vision` CPU NEON for system-memory `NV12`/`RGB`/`BGR` or platforms without a hardware GPU. **Do not insert `videoconvert ! video/x-raw,format=RGB` before `pandorayolo11preproc`** on decoded video streams.

Straight-line serial single-stream fragment:

```bash
qtic2vdec ! "video/x-raw(memory:GBM),format=NV12" \
  ! queue ! pandorayolo11preproc \
  ! queue ! pandorayolo11infer model=models/yolo11s precision=w8a8 \
  ! queue ! pandorayolo11post class-id=0 score-threshold=0.25 \
  ! pandoraoverlay ! ...
```

### Choose the model and precision

Set `model` on `pandorayolo11infer` to any YOLO11 model directory containing `model.json` and `<soc>/<precision>/<name>.bin.aidem` (for example `models/yolo11s`, `models/yolo11n`, `models/yolo11m`, `models/yolo11l`, `models/yolo11x`, or a custom model directory). Set `precision` to `w8a8` (official models; custom models may also provide `w8a16` or `fp16`), or leave empty to use `default_precision` from `model.json`. Missing files or unsupported precisions for the current SoC fail immediately at `NULL -> READY` with the exact missing path or available precisions. To switch model or precision, stop the pipeline (`NULL`), update `model` / `precision`, and restart.

### Choose the streams

Connect only the streams you want analyzed to `pre.sink_%u` and `post.src_%u`; unanalyzed streams bypass the chain directly to the composer or sink. To run a different model, precision, or threshold set on another subset of streams, add a second `preproc -> infer -> post` chain in the same pipeline.

## Properties

### `pandorayolo11preproc`

| Property | Type | Default | Range | Applies | Meaning |
| --- | --- | --- | --- | --- | --- |
| `backend` | enum | `auto` | `auto`, `egl`, `cpu` | at start | Preprocessing backend: `auto` uses `Pandora::VisionEgl` (QTI Adreno / Mesa Freedreno) for DMA-BUF NV12 with CPU NEON fallback |
| `batch-timeout-ms` | uint | `40` | `1..1000` | at start | Maximum wait (ms) to gather frames across active streams into one batch |
| `max-batch` | uint | `32` | `1..32` | at start | Maximum number of streams/frames batched together; excess `sink_%u` requests are refused |
| `model` | string | `NULL` | path | at start | Optional fallback model directory to read input dimensions when not linked to `pandorayolo11infer` |
| `interval` | uint | `0` | `0..1000` | live | Frames skipped between inferences per stream (`0` = every frame, `1` = every 2nd frame, `2` = every 3rd frame); skipped frames pass straight through reusing the last boxes |
| `batches` | uint64 | `0` | `0..MAX` | read-only | Total batches emitted so far |
| `egl-active` | boolean | `FALSE` | `TRUE` / `FALSE` | read-only | `TRUE` when `Pandora::VisionEgl` (EGL 1.5 + GLES 3.2 Compute Shader) preprocessing is active |

### `pandorayolo11infer`

| Property | Type | Default | Range | Applies | Meaning |
| --- | --- | --- | --- | --- | --- |
| `model` | string | `NULL` | path | at start | YOLO11 model directory (`model.json` and `<soc>/<precision>/` files) |
| `precision` | string | `NULL` | `w8a8` (official), or `w8a16`/`fp16` (custom), or empty | at start | Model precision; empty uses `default_precision` from `model.json` |
| `performance-mode` | enum | `burst` | `burst`, `sustained-high-performance`, `high-performance`, `balanced`, `power-saver`, `high-power-saver`, `low-power-saver`, `low-balanced` | at start | Pandora Runtime NPU performance mode |
| `priority` | enum | `normal` | `low`, `normal`, `normal-high`, `high` | at start | Pandora Runtime NPU execution priority |
| `device-id` | uint | `0` | `0..MAX` | at start | NPU device ID forwarded to `pandora_runtime_config_t.device_id` (`0` on single-NPU SoCs; `0` or `1` on dual-NPU devices); invalid IDs fail at start without fallback |
| `batches` | uint64 | `0` | `0..MAX` | read-only | Total NPU inference batches executed so far |
| `last-inference-ms` | double | `0.0` | `0.0..1e9` | read-only | Duration in milliseconds of the last NPU batch execution |

### `pandorayolo11post`

| Property | Type | Default | Range | Applies | Meaning |
| --- | --- | --- | --- | --- | --- |
| `score-threshold` | float | `0.25` | `0.01..1.0` | live | Minimum `objectness x class` confidence score |
| `iou-threshold` | float | `0.45` | `0.0..1.0` | live | Per-class greedy NMS IoU threshold |
| `class-id` | int | `-1` | `-1..4095` | live | Keep a single class index (`0` = `person` in COCO models), or `-1` for all classes |
| `attach-meta` | boolean | `TRUE` | `TRUE` / `FALSE` | live | Attach `GstVideoRegionOfInterestMeta` (`ObjectDetection`) to each output frame |
| `post-messages` | boolean | `FALSE` | `TRUE` / `FALSE` | live | Post a `pandora-detections` element message on the bus per frame |
| `frames` | uint64 | `0` | `0..MAX` | read-only | Total output frames emitted across all streams |

"at start" properties take effect on `NULL -> READY` (or `READY -> PAUSED` for `preproc` backend setup). "live" properties (`preproc.interval` and all `post` controls) are thread-safe and take effect immediately on the next batch without restarting the pipeline.

## Set properties

Pipeline description:

```bash
gst-launch-1.0 ... ! queue ! pandorayolo11preproc backend=auto interval=0 \
  ! queue ! pandorayolo11infer model=models/yolo11s precision=w8a8 device-id=0 \
  ! queue ! pandorayolo11post score-threshold=0.35 iou-threshold=0.45 class-id=0 ! ...
```

C (`g_object_set`):

```c
g_object_set(preproc, "interval", (guint)1, NULL);
g_object_set(infer, "model", "models/yolo11s", "precision", "w8a8", "device-id", (guint)0, NULL);
g_object_set(post, "score-threshold", 0.35f, "class-id", 0, "post-messages", TRUE, NULL);
```

Python (`set_property`):

```python
preproc.set_property("interval", 1)
infer.set_property("model", "models/yolo11s")
infer.set_property("precision", "w8a8")
infer.set_property("device-id", 0)
post.set_property("score-threshold", 0.35)
post.set_property("class-id", 0)
```

## Classes

Classes come from the `labels` array in the loaded model folder's `model.json` (0-based index = `class-id`; in COCO YOLO11 models, `0` is `person`). List the classes of any model folder with:

```bash
python3 -c 'import json; print("\n".join(f"{i}: {n}" for i, n in enumerate(json.load(open("models/yolo11s/model.json"))["labels"])))'
```

## Outputs

- **Buffer metadata (`attach-meta=true`)**: `pandorayolo11post` attaches one `GstVideoRegionOfInterestMeta` per detection in source-image pixels, numbered `id = 0..N-1` on each buffer. Each ROI meta carries an `ObjectDetection` `GstStructure` with fields: `label` (`string`), `confidence` (`double`, percentage `0..100`), `class-id` (`int`), and `color` (`uint`, ARGB). See `examples/04_read_results/read_results.py` and `read_results.c` for reading boxes in Python and C.
- **Bus messages (`post-messages=true`)**: `pandorayolo11post` posts an element message named `pandora-detections` with fields: `stream` (`uint`, matching `sink_%u` / `src_%u`), `pts` (`guint64`), `count` (`uint`), and `detections` (`GST_TYPE_LIST` of `box` structures containing `x1`, `y1`, `x2`, `y2`, `score` as `float`, `class-id` as `int`, and `label` as `string`).

## How it works

- **Three-stage pipelined serial execution**: `queue` elements between `preproc`, `infer`, and `post` overlap GPU/CPU preprocessing, QNN NPU batch execution, and stateless post-processing across consecutive batches.
- **Zero-copy frame passthrough & 100% synchronization**: Original frame buffers travel inside custom batch metadata without `tee` or `metamux`, guaranteeing every output frame carries its exact detections with zero deadlock.
- **Buffer pool reuse**: Both `pandorayolo11preproc` and `pandorayolo11infer` reuse large batch tensor allocations via `GstBufferPool` to avoid per-batch `mmap`/`munmap` page faults.
- **Live stream overload control**: Place `queue max-size-buffers=1 leaky=downstream` before `preproc` on live RTSP/camera streams so stale frames drop at the entry without building latency, and adjust `preproc.interval` live (`0`, `1`, `2`, …) to sustain full frame rate across high stream counts.

## `pandoraoverlay`

Shipped alongside `libgstpandorayolo11.so` in `gstreamer/plugins/libgstpandoraoverlay.so` (unchanged from the pinned `pandora-gstreamer` release). It draws `GstVideoRegionOfInterestMeta` boxes and labels in-place on `NV12` buffers using the `ObjectDetection` `color` field.

## Errors and limits

| Situation | What happens |
| --- | --- |
| No valid device license | `pandorayolo11infer` refuses `NULL -> READY` and posts an authorization error on the bus |
| Invalid `device-id` | Pandora Runtime rejects the unavailable NPU device ID at `NULL -> READY` without falling back to `0` |
| Missing model directory or precision file | `pandorayolo11infer` refuses `NULL -> READY` with the missing path or available precisions |
| `backend=egl` without hardware EGL/DRM | `pandorayolo11preproc` refuses `READY -> PAUSED` with the EGL error (`backend=auto` falls back to CPU NEON) |
| More than `max-batch` (32) streams | `pandorayolo11preproc` refuses additional `sink_%u` pad requests |

Hardware video decoder session limits depend on the board and system image (typically up to 16 concurrent hardware decoders alongside hardware encoding on flagship SoCs). Raise the file descriptor limit (`ulimit -n 65536`) for high stream counts. See [basics/README.md](basics/README.md) for board-wide GStreamer notes.
