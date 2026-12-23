![CAPIO-CL Logo](https://raw.githubusercontent.com/High-Performance-IO/CAPIO-CL/main/media/capio-cl-logo.svg)

# CAPIO-CL — Cross-Application Programmable I/O Coordination Language

[![CI](https://github.com/High-Performance-IO/CAPIO-CL/actions/workflows/ci-test.yml/badge.svg)](https://github.com/High-Performance-IO/CAPIO-CL/actions/workflows/ci-test.yml)
[![Python Bindings](https://github.com/High-Performance-IO/CAPIO-CL/actions/workflows/python-bindings.yml/badge.svg)](https://github.com/High-Performance-IO/CAPIO-CL/actions/workflows/python-bindings.yml)
[![RISC-V Unit tests](https://github.com/High-Performance-IO/CAPIO-CL/actions/workflows/riscv.yml/badge.svg)](https://github.com/High-Performance-IO/CAPIO-CL/actions/workflows/riscv.yml)
[![codecov](https://codecov.io/gh/High-Performance-IO/CAPIO-CL/graph/badge.svg)](https://codecov.io/gh/High-Performance-IO/CAPIO-CL)

![CMake](https://img.shields.io/badge/CMake-%E2%89%A53.15-blue?logo=cmake&logoColor=white)
![C++](https://img.shields.io/badge/C%2B%2B-%E2%89%A517-blueviolet?logo=c%2B%2B&logoColor=white)
![Python Bindings](https://img.shields.io/badge/Python_Bindings-3.10–3.14-darkgreen?style=flat&logo=python&logoColor=white&labelColor=gray)

#### Platform support

| OS / Arch                                                                          | ![x86_64](https://img.shields.io/badge/x86__64-121212?logo=intel&logoColor=blue) | ![ARM](https://img.shields.io/badge/ARM-121212?logo=arm&logoColor=0091BD) | ![RISC-V](https://img.shields.io/badge/RISC--V-121212?logo=riscv&logoColor=F9A825) |
|------------------------------------------------------------------------------------|----------------------------------------------------------------------------------|---------------------------------------------------------------------------|------------------------------------------------------------------------------------|
| ![Ubuntu](https://img.shields.io/badge/Ubuntu-121212?logo=ubuntu&logoColor=E95420) | YES                                                                              | YES                                                                       | YES                                                                                |
| ![macOS](https://img.shields.io/badge/macOS-121212?logo=apple&logoColor=white)     | No CI/CD support                                                                              | YES                                                                       | N.A.                                                                               |

#### Publications

- [![Core Language](https://img.shields.io/badge/Core%20Language-10.1007%2Fs10766--025--00789--0-%23cc5500?logo=doi&logoColor=white&labelColor=2b2b2b)](https://doi.org/10.1007/s10766-025-00789-0)
- [![Metadata Streaming](https://img.shields.io/badge/Metadata%20Streaming-10.1145%2F3731599.3767577-%23cc5500?logo=doi&logoColor=white&labelColor=2b2b2b)](https://doi.org/10.1145/3731599.3767577)

**CAPIO-CL** is a novel I/O coordination language that enables users to annotate file-based workflow data dependencies
with **synchronization semantics** for files and directories.
Designed to facilitate **transparent overlap between computation and I/O operations**, CAPIO-CL allows multiple
producer–consumer application modules to coordinate efficiently using a **YAML or JSON syntax**.

## Install

The Python module is on PyPI:

```bash
pip install py_capio_cl
```

The C++ library needs a C++17 compiler, CMake 3.15 or newer and `bash`. CMake downloads the other dependencies:

```bash
git clone https://github.com/High-Performance-IO/CAPIO-CL.git
cmake -S CAPIO-CL -B CAPIO-CL/build -DCMAKE_BUILD_TYPE=Release
cmake --build CAPIO-CL/build -j
cmake --install CAPIO-CL/build --prefix /usr/local
```

## Quick start

Create a document from Python:

```python
from py_capio_cl import Engine, serialize

engine = Engine()
engine.newFile("Hello_World.txt")
engine.print()

serialize(engine, "my_workflow.yaml")
```

The same in C++:

```c++
#include "capiocl.hpp"
#include "capiocl/engine.h"
#include "capiocl/serializer.h"

int main() {
    capiocl::engine::Engine engine;
    engine.newFile("Hello_World.txt");
    engine.print();

    capiocl::serializer::Serializer::dump(engine, "my_workflow.yaml");
    return 0;
}
```

## Documentation

- [User guide](https://capio.hpc4ai.it/docs/capiocl/capiocl_user.html): the language, its semantics, and the runtime configuration
- [Developer guide](https://capio.hpc4ai.it/docs/capiocl/capiocl_developer.html): CMake options, use in another project, C++ and Python interfaces

The pages are in [capio-tools](https://github.com/High-Performance-IO/capio-tools/tree/master/manual/capiocl), which also
has an editor of CAPIO-CL documents.

## Developing team

| Name                         | Role                          | Contact                                                                                                      |
|------------------------------|-------------------------------|--------------------------------------------------------------------------------------------------------------|
| **Marco Edoardo Santimaria** | Designer and Maintainer       | [email](mailto:marcoedoardo.santimaria@unito.it) |
| **Iacopo Colonnelli**        | Workflows Expert and Designer | [email](mailto:iacopo.colonnelli@unito.it)    |
| **Massimo Torquati**         | Designer                      | [email](mailto:massimo.torquati@unipi.it) \| [Homepage](http://calvados.di.unipi.it/paragroup/torquati/)     |
| **Marco Aldinucci**          | Designer                      | [email](mailto:marco.aldinucci@unito.it)  \| [Homepage](https://alpha.di.unito.it/marco-aldinucci/)          |

### Former Members

| Name                            | Role     | Contact                                                                                                          |
|---------------------------------|----------|------------------------------------------------------------------------------------------------------------------|
| **Alberto Riccardo Martinelli** | Designer | [email](mailto:albertoriccardo.martinelli@unito.it) |
