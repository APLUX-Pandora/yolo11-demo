# YOLO11

<p align="center">
  <a href="https://huggingface.co/APLUX-Pandora/YOLO11"><img src="https://img.shields.io/badge/Hugging%20Face-YOLO11-E3B800?style=for-the-badge&amp;logo=huggingface&amp;logoColor=FFD21E&amp;labelColor=555555" alt="Hugging Face: YOLO11"></a>
  <a href="https://github.com/APLUX-Pandora/yolo11-demo"><img src="https://img.shields.io/badge/GitHub-YOLO11-000000?style=for-the-badge&amp;logo=github&amp;logoColor=white&amp;labelColor=555555" alt="GitHub: YOLO11"></a>
</p>

Run YOLO11 object detection on a Qualcomm NPU, from single images and batches in Python to many video streams in GStreamer pipelines. All five sizes (n, s, m, l, x), in w8a8, use the same SDK and GStreamer elements: to switch models, change only the model directory. Your own fine-tuned YOLO11, with its own classes and input size, plugs in the same way.

Based on [Ultralytics YOLO11](https://github.com/ultralytics/yolo11).

**Demo recording:** reserved for a post-release recording.

## 1. Install

Clone the Demo and enter its root directory:

```bash
git clone https://github.com/APLUX-Pandora/yolo11-demo.git
cd yolo11-demo
```

### Prepare the device

Use a compatible Linux device with Aidlux LMS and the required drivers, DSP firmware and BSP/FastRPC support. The SDK includes its QNN runtime libraries; no separate QNN installation or path configuration is required.

Check the activation:

```bash
sudo lms check
```

Continue only when it returns true.

### Install the Demo and SDK

Use Python 3.10–3.12. Create and activate the Demo environment, then install:

```bash
python3 -m venv .venv
source .venv/bin/activate
python -m pip install -r requirements.txt
```

This installs the SDK, the Web Demo and the Hugging Face CLI. To use only the SDK in your own application, see the [SDK installation](sdk/README.md#install).

## 2. Get the model

Each size is a folder with one `model.json`, and in it one model file per device and precision. Download only what you use. The command below gets YOLO11s in w8a8 for QCS8550, two files: `models/yolo11s/model.json` and `models/yolo11s/qcs8550/w8a8/yolo11s.bin.aidem`.

For a private model, run `hf auth login` first.

```bash
hf download APLUX-Pandora/YOLO11 --local-dir models --include "yolo11s/model.json" --include "yolo11s/qcs8550/w8a8/*"
```

For another size or device, change those folder names; the [targets](docs/MODEL_SETUP.md#targets) list them.

To use your own fine-tuned YOLO11, convert it with AIMO and add it as a model folder: see [Use your own model](docs/CUSTOM_MODEL.md).

## 3. Run the Web Demo

```bash
bash demo/python/run.sh --port 51120
bash demo/gstreamer/run.sh --port 51121
```

Open `http://<device-ip>:51120/` for single-image detection (pick a sample image or upload a photo and click **Detect**), or `http://<device-ip>:51121/` to run 8 video streams by default (up to 16) through the GStreamer elements and serve the result as RTSP (`rtsp://<device-ip>:8554/overview` and `/zoom`) for VLC. Sample videos are bundled in `samples/videos/`.

Stop either Demo with `Ctrl+C`. See the [Web Demo guide](demo/README.md).

## 4. Python Usage

In the same environment, from the Demo root:

```python
from pandora_yolo11 import ObjectDetectionModel

with ObjectDetectionModel.from_pretrained("models/yolo11s", precision="w8a8") as model:
    detections = model("examples/assets/street.jpg")
    for box, label, score in zip(detections.boxes, detections.labels, detections.scores):
        print(label, round(float(score), 2), box.round().tolist())
```

The model folder sets the size, `precision` sets the precision:

| Where | Size | Precision |
| --- | --- | --- |
| Python | `from_pretrained("models/yolo11s")` | `precision="w8a8"` |
| GStreamer element | `model=models/yolo11s` | `precision=w8a8` |
| GStreamer examples | `MODEL=models/yolo11s` | `PRECISION=w8a8` |
| Web Demo | **Model** list, or `--model yolo11s` | **Precision** list, or `--precision w8a8` |

`model.detect_batch(images)` detects 1–32 images with one NPU execution. `model.labels` lists the model's classes; the index is the class id. More in the [Python API](sdk/PYTHON_API.md) and [examples](examples/README.md).

## 5. GStreamer

`pandorayolo11preproc`, `pandorayolo11infer`, and `pandorayolo11post` add three-stage pipelined detection to video pipelines built from the board's hardware elements. Decode a video, detect the persons, encode the result and watch it as an RTSP stream:

```bash
source gstreamer/setup_env.sh
gstreamer/examples/01_quick_start.sh   # prints rtsp://<device-ip>:8554/detect
```

Open the printed `rtsp://` address in VLC or ffplay on your computer. More in the [GStreamer guide](gstreamer/README.md): the pipeline, the GStreamer basics and advanced examples.

To set the model and precision explicitly (or switch to another downloaded model folder and precision):

```bash
MODEL=models/yolo11s PRECISION=w8a8 gstreamer/examples/01_quick_start.sh
```

In your own pipeline, insert `queue ! pandorayolo11preproc ! queue ! pandorayolo11infer model=models/yolo11s precision=w8a8 ! queue ! pandorayolo11post` after the hardware decoder.

## Documentation

- [Model setup](docs/MODEL_SETUP.md): device requirements, targets, download and folder layout
- [Use your own model](docs/CUSTOM_MODEL.md): convert a YOLO11 you trained with AIMO, its parameters, and how to switch to it
- [Python API](sdk/PYTHON_API.md): every public class, method and parameter
- [Runtime options](sdk/RUNTIME_API.md): device, performance mode and CPU affinity settings
- [C ABI](docs/C_ABI.md): native integration
- [GStreamer guide](gstreamer/README.md): `pandorayolo11preproc`/`pandorayolo11infer`/`pandorayolo11post` and `pandoraoverlay` in official Qualcomm pipelines and [basics](gstreamer/basics/README.md)
- [GStreamer plugin API](gstreamer/PLUGIN_API.md): element properties, capabilities, metadata and reading results
- [Examples](examples/README.md): runnable Python examples

## License

See [LICENSING.md](LICENSING.md), [NOTICE](NOTICE) and [LICENSES](LICENSES/).
