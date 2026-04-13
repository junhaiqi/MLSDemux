# MLSDemux

**MLSDemux** is a GPU-accelerated, multi-scale DTW demultiplexer for nanopore direct-RNA sequencing (dRNA-seq). It identifies the barcode (from [WarpDemux](https://github.com/KleistLab/WarpDemuX)) identity of each read directly from the raw ionic-current signal, using a three-stage progressive Dynamic Time Warping (DTW) pipeline that eliminates the need for base-calling.

MLSDemux demultiplexes nanopore dRNA-seq reads by comparing raw ionic-current signal segments to a library of barcode template signals using GPU-accelerated DTW. The pipeline operates in three progressive stages with increasing signal resolution (s1 < s2 < s3 events). Reads that can be confidently classified at an early stage are not processed further, minimising compute. Classification uses a majority-vote ladder over the top-30 nearest templates, with a configurable strictness factor per stage.

```
POD5 file
   │
   ▼
Signal pre-processing
  (downsample → adapter peak → polyA boundary → RTA segmentation → z-score normalisation)
   │
   ▼
Stage 1  (s1 events, strictest ladder)   ──classified──▶  output
   │ unclassified
   ▼
Stage 2  (s2 events, medium ladder)      ──classified──▶  output
   │ unclassified
   ▼
Stage 3  (s3 events, most permissive)    ──classified──▶  output
   │ remaining
   ▼
   "None"
```
---

## Getting Started

```bash
# Build MLSDemux
git clone <repo_url>
cd MLSDemux
chomd +x install.sh && ./install && cd build # C++17 + CUDA required

# Run demultiplexing with a built-in 4-barcode model
./MLSDemux input.pod5 -m WDX4_rna004_v1_0 -o result.tsv -t 16

# Run with a custom model directory
./MLSDemux input.pod5 -m WDX4_rna004_v1_0 -p /path/to/model -o result.tsv -t 16

# Run with developer-tuned scale parameters
./MLSDemux input.pod5 -m WDX6_rna004_v1_0 -o result.tsv -t 16 -1 500 -2 600 -3 700

# Test example
./MLSDemux ../test/test.pod5 -m WDX2_rna004_v1_0 -o ../test/mlsd.test.out.tsv

```
---

## Table of Contents

- [Requirements](#requirements)
- [Installation (Build from Source)](#installation-build-from-source)
- [Run Without Installation](#run-without-installation)
- [Docker Image Build & Deploy](#docker-image-build--deploy)
- [Models](#models)
- [Usage](#usage)
- [Output](#output)
- [License](#license)

---

## Requirements

| Requirement | Version |
|-------------|---------|
| Linux | x86-64 |
| GCC | ≥ 9.3.0 |
| CMake | ≥ 3.18 |
| CUDA Toolkit | ≥ 12.0 |
| NVIDIA Driver | ≥ 450.80.02 |
| OpenMP | bundled with GCC |
| libpod5_format | provided in `extern/Pod5/lib/libpod5_format.so` |

---

## Installation (Build from Source)

The easiest way to build MLSDemux from source is to use the provided `install.sh` script. It handles the entire build process in one step, including the HDF5 dependency.

```bash
cd MLSDemux/
chmod +x install.sh
./install.sh
```

`install.sh` performs the following actions automatically:
1. Runs `setup_dependencies.sh` to compile HDF5 from `extern/hdf5/` into `extern/hdf5/build/` and install the pre-built VBZ HDF5 plugin.
2. Removes any existing `build/` directory and re-configures the project with CMake.
3. Compiles the `MLSDemux` binary with all available CPU cores.

After the script finishes, the executable will be located at `build/MLSDemux`.

---

## Run Without Installation

A convenience launcher `run.sh` is provided at the project root. It automatically:
- Sets `LD_LIBRARY_PATH` and `HDF5_PLUGIN_PATH` to the bundled dependencies.
- Injects `-p <project_root>/model/` if you do not explicitly provide a `-p` argument, so the model directory is always resolved correctly regardless of your current working directory.

```bash
cd MLSDemux/

# Show help
./run.sh -h

# Run with a built-in 4-barcode model
./run.sh test/test.pod5 -m WDX4_rna004_v1_0 -o result.tsv -t 16

# Run from a different working directory
/tmp/MLSDemux/run.sh /data/input.pod5 -m WDX4_rna004_v1_0 -o /data/result.tsv -t 16
```

If you prefer to run the binary directly, set the environment variables manually:

```bash
export LD_LIBRARY_PATH="$(pwd)/extern/Pod5/lib:$(pwd)/extern/hdf5/build/lib:${LD_LIBRARY_PATH}"
export HDF5_PLUGIN_PATH="$(pwd)/extern/hdf5/build/lib"
./build/MLSDemux test/test.pod5 -m WDX4_rna004_v1_0 -p ./model -o result.tsv -t 16
```

---

## Docker Image Build & Deploy

Using Docker allows you to create a **fully self-contained environment** that can be transferred to any server with an NVIDIA container runtime, eliminating all host dependency issues.

### 1. Build the Docker Image

> **Note:** The base image `nvidia/cuda:11.8.0-devel-ubuntu22.04` must be pulled from Docker Hub. If your current machine has no internet access, copy the entire project directory to an online machine first, build the image there, and then transfer the exported `.tar` back.

On a machine with internet access:

```bash
cd MLSDemux/

# Option A: use the helper script
chmod +x docker_build_and_save.sh
./docker_build_and_save.sh

# Option B: run it manually
docker build -t mlsdemux:latest .
```

### 2. Save the Image to a Tar Archive

After building, export the image so it can be moved offline:

```bash
# Using the helper script (already does this)
# Output: mlsdemux-image.tar

# Or manually:
docker save mlsdemux:latest -o mlsdemux-image.tar
```

### 3. Transfer to the Target Server

Copy the `.tar` file to any server that has Docker and the NVIDIA Container Toolkit installed:

```bash
scp mlsdemux-image.tar user@target-server:/data/
```

### 4. Load and Run on the Target Server

```bash
ssh user@target-server

# Load the image
docker load -i /data/mlsdemux-image.tar

# Verify it is available
docker images | grep mlsdemux

# Run with GPU support (adjust input/output paths as needed)
docker run --rm --gpus all \
    -v /data/your_pod5_files:/workspace \
    mlsdemux:latest \
    /workspace/input.pod5 -m WDX4_rna004_v1_0 -o /workspace/result.tsv -t 16
```

#### Additional Docker Commands

Show help inside the container:
```bash
docker run --rm mlsdemux:latest -h
```

Open an interactive shell inside the container for debugging:
```bash
docker run --rm -it --gpus all --entrypoint /bin/bash mlsdemux:latest
```

---

## Models

Built-in barcode models are located under `model/`. The model name passed via `-m` maps directly to a subdirectory containing one `.txt` template file per signal (one signal value per line, z-score normalised).

| Model name | #Samples | Chemistry | Library Type | WDX Barcodes Used |
|---|---|---|---|---|
| `WDX2_rna004_v1_0` | 2 | RNA004 | polyA RNA | WDX_bc04, WDX_bc07 |
| `WDX3_rna004_v1_0` | 3 | RNA004 | polyA RNA | WDX_bc03, WDX_bc04, WDX_bc07 |
| `WDX4_rna004_v1_0` | 4 | RNA004 | polyA RNA | WDX_bc03, WDX_bc04, WDX_bc05, WDX_bc07 |
| `WDX4b_rna004_v1_0` | 4 | RNA004 | polyA RNA |WDX_bc04, WDX_bc05, WDX_bc07 WDX_bc11 |
| `WDX4c_rna004_v1_0` | 4 | RNA004 | polyA RNA | WDX_bc04, WDX_bc05, WDX_bc06  WDX_bc11 |
| `WDX5_rna004_v1_0` | 5 | RNA004 | polyA RNA | WDX_bc04, WDX_bc05, WDX_bc06, WDX_bc07, WDX_bc11 |
| `WDX6_rna004_v1_0` | 6 | RNA004 | polyA RNA | WDX_bc04, WDX_bc05, WDX_bc06, WDX_bc07, WDX_bc11, WDX_bc12 |

A custom model directory can be supplied via `-p`. The directory should follow the same layout: one subdirectory per barcode (e.g. `bc01/`, `bc02/`, …) containing `.txt` template signal files.

---

## Usage

```
Version 1.0.0
Usage: MLSDemux [Options:] <in.pod5> -m <model> -o <out.tsv>

User Options:
  -o STR     Output TSV file for demultiplexing results  [required]
  -m STR     Demultiplexing model name                   [required]
             Available: WDX2_rna004_v1_0, WDX3_rna004_v1_0, WDX4_rna004_v1_0, WDX4b_rna004_v1_0, WDX4c_rna004_v1_0, WDX5_rna004_v1_0,
             WDX6_rna004_v1_0
  -p STR     Path to the model directory [default: ../model/]
  -b INT     Batch size (reads processed per GPU call)   [default: 4000]
  -t INT     Number of CPU threads                       [default: 4]

Developer Options:
  -s INT     Suffix length of the RTA signal used for demultiplexing
             (must be < 1000)                            [default: model-specific]
  -1 INT     Compressed signal length at scale 1 (coarsest)   [default: model-specific]
  -2 INT     Compressed signal length at scale 2              [default: model-specific]
  -3 INT     Compressed signal length at scale 3 (finest)     [default: model-specific]
```

Default scale parameters per model:

| Model | `-s` | `-1` | `-2` | `-3` |
|---|---|---|---|---|
| WDX2 | 800 | 350 | 650 | 700 |
| WDX3 | 800 | 350 | 650 | 700 |
| WDX4 | 800 | 350 | 650 | 700 |
| WDX4b | 800 | 350 | 650 | 700 |
| WDX4c | 800 | 350 | 650 | 700 |
| WDX5 | 800 | 350 | 650 | 700 |
| WDX6 | 800 | 350 | 650 | 700 |

---

## Output

MLSDemux writes a tab-separated file with three columns per read:

| Column | Description |
|--------|-------------|
| `read_id` | Nanopore read UUID |
| `barcode` | Predicted barcode label (e.g. `bc03`), or `None` if unclassified |
| `stage` | DTW stage at which the read was classified (`1`, `2`, `3`, or `None`) |

Example:

```
a1b2c3d4-...    bc03    1
e5f6a7b8-...    bc07    2
c9d0e1f2-...    None    None
```

### Progress Bar

During processing, a tqdm-style progress bar displays the overall completion:

```
Processing 20 batches...
[████████████████████▶                     ] 50.0% 10/20
```

The progress bar updates after each batch completes, showing:
- Visual progress with block characters
- Percentage completion
- Current batch / total batches

### Performance Statistics

After completion, MLSDemux prints detailed performance statistics:

```
========================================
Performance Statistics
========================================
Wall clock time:    45 s (45231 ms)
CPU time:           123.5 s
Memory usage (RSS): 2048 MB
========================================
```

---

## License

MIT License.
