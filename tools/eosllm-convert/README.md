# eosllm-convert

Host-only utility that converts `.gguf` files into eosllm's native `.eosm`
format. Conversion of HuggingFace `safetensors` checkpoints and
activation-aware calibration (AWQ-style) are planned.

Python is permitted here because:

- the eosllm runtime is pure C99 with no third-party deps;
- the converter is host-only and never linked into the engine;
- `safetensors`, `gguf`, and AWQ/GPTQ calibration are not available as
  permissively-licensed C libraries.

## Status

| Subcommand | State |
|---|---|
| `from-gguf <path.gguf> -o model.eosm` | Works. Tensor bytes are copied as they are. |
| `from-hf <repo_or_path> --quant q4_k -o model.eosm` | Not implemented; prints a message and exits 1. |
| `calibrate --quant q1_58 --dataset wikitext-2` | Not implemented; prints a message and exits 1. |

There are two programs with this name:

- the C program in `main.c`, built by `make convert` and included in the
  release packages. It has the `from-gguf` subcommand only.
- the Python package in `eosllm_convert/`. Its `from-gguf` runs the C
  program, which it looks for in `$EOSLLM_CONVERT_BIN`, then in this
  folder, then on `PATH`.

```
make convert
tools/eosllm-convert/eosllm-convert from-gguf model.gguf -o model.eosm
```

## Install the Python package

```
pip install -e .
```
