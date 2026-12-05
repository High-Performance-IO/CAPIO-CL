# Getting started {#md_getting__started}

## Requirements

- A C++17 compiler
- CMake 3.15 or newer
- `bash`, used while configuring to embed the JSON schemas into the library
- libcurl, only to build the tests

The other dependencies (jsoncons, yaml-cpp, toml++ and CALF, plus GoogleTest and pybind11 when
needed) are used from the system if installed, and downloaded by CMake otherwise.

## Build and install

```bash
git clone https://github.com/High-Performance-IO/CAPIO-CL.git
cmake -S CAPIO-CL -B CAPIO-CL/build -DCMAKE_BUILD_TYPE=Release
cmake --build CAPIO-CL/build -j
cmake --install CAPIO-CL/build --prefix /usr/local
```

| CMake option            | Default                          | Effect                                |
|-------------------------|----------------------------------|---------------------------------------|
| `CAPIO_CL_BUILD_TESTS`  | `OFF`                            | Build the `CAPIO_CL_tests` executable |
| `BUILD_PYTHON_BINDINGS` | `OFF`                            | Build the Python module               |
| `CAPIO_CL_INSTALL`      | `ON` for a standalone build      | Add the install rules                 |
| `CALF_PROTOBUF`         | `OFF` in Release, `ON` otherwise | Protobuf logging backend              |

## Use the library in a CMake project

With an installed CAPIO-CL:

```cmake
find_package(CAPIO-CL CONFIG REQUIRED)
target_link_libraries(my_target PRIVATE CAPIO-CL::libcapio_cl)
```

The CMake package is not exported when `CALF_PROTOBUF` is `ON` and CALF is downloaded during the
build: install a Release build, or set `-DCALF_PROTOBUF=OFF`.

Without installing it:

```cmake
include(FetchContent)
FetchContent_Declare(
        capio_cl
        GIT_REPOSITORY https://github.com/High-Performance-IO/CAPIO-CL.git
        GIT_TAG main
)
FetchContent_MakeAvailable(capio_cl)
target_link_libraries(my_target PRIVATE libcapio_cl)
```

## Python

```bash
pip install py_capio_cl     # released versions, from PyPI
pip install .               # from the root of a source checkout
```

## A first document

A sequencer writes a file that an aligner reads while it is still being written:

```yaml
version: "2.0"
name: genomics_pipeline

graph:
  - data/raw/reads.fastq:
      type: file
      producers: [sequencer]
      consumers: [aligner]
      streaming:
        commit: on_close      # complete at the first close()
        mode: no_update       # readable while being written
      storage:
        media: memory
```

```json
{
  "version": "2.0",
  "name": "genomics_pipeline",
  "graph": [
    {
      "data/raw/reads.fastq": {
        "type": "file",
        "producers": ["sequencer"],
        "consumers": ["aligner"],
        "streaming": { "commit": "on_close", "mode": "no_update" },
        "storage": { "media": "memory" }
      }
    }
  ]
}
```

## Load it

Save the YAML form as `workflow.yaml`. In C++:

```cpp
#include <iostream>
#include <memory>

#include "capiocl.hpp"
#include "capiocl/engine.h"
#include "capiocl/parser.h"

int main() {
    capiocl::configuration::CapioClConfiguration config(
        {{"capiocl.config_path", "workflow.yaml"}});
    std::unique_ptr<capiocl::engine::Engine> engine(capiocl::parser::Parser::parse(config));

    std::cout << engine->getCommitRule("data/raw/reads.fastq") << std::endl; // on_close
    engine->print();
}
```

In Python:

```python
import py_capio_cl

config = py_capio_cl.CapioClConfiguration({"capiocl.config_path": "workflow.yaml"})
engine = py_capio_cl.Parser.parse(config)

print(engine.getCommitRule("data/raw/reads.fastq"))  # on_close
```

Continue with the [semantics](semantics.md) of the rules, or the
[programming guide](programming.md).
