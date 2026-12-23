# Programming guide {#md_programming}

The library revolves around three classes: capiocl::parser::Parser builds a
capiocl::engine::Engine from a document, the engine answers questions about paths, and
capiocl::serializer::Serializer writes it back to a file.

## Parsing

Parser::parse takes a [runtime configuration](configuration.md), whose `capiocl.config_path`
key names the document to load. Without it, the engine starts empty. A 2.0 document, in YAML or
JSON, carries its own parameters, so the configuration only needs to name it:

```cpp
capiocl::configuration::CapioClConfiguration config({{"capiocl.config_path", "workflow.yaml"}});
std::unique_ptr<capiocl::engine::Engine> engine(capiocl::parser::Parser::parse(config));
```

Documents of version 1.0 and 1.1 keep their parameters in a TOML file, loaded with
`config.load("runtime.toml")`.

Invalid documents raise capiocl::parser::ParserException. Syntax errors in a JSON document are
reported with the exceptions of jsoncons.

## Querying and changing rules

```cpp
if (engine->isProducer(path, "aligner") && engine->getCommitRule(path) == "on_close") {
    engine->increaseCloseCount(path); // record one close(), and commit when due
}

bool ready = engine->isCommitted(path);
engine->setPermanent(path, true);
```

A path without a rule of its own takes the rule of the longest matching glob pattern. Querying
such a path may add an entry for it to the engine.

An engine can also be built by hand, without any document:

```cpp
capiocl::engine::Engine engine;
engine.setWorkflowName("example");

std::string producer = "writer";
engine.addProducer("out.dat", producer);
engine.setCommitRule("out.dat", capiocl::commitRules::ON_CLOSE);
engine.setFireRule("out.dat", capiocl::fireRules::NO_UPDATE);
```

## Writing documents

```cpp
#include "capiocl/serializer.h"

capiocl::serializer::Serializer::dump(engine, "workflow.yaml");        // 2.0, always YAML
capiocl::serializer::Serializer::dump(engine, "legacy.json", false,
                                      capiocl::CAPIO_CL_VERSION::V1_1); // 1.1
```

The third argument, `compress`, replaces files of a directory that share the same rule with a
wildcard. Versions 1.0 and 1.1 are always written as JSON, and cannot hold `aliases`, `crypto`
or `home_node`. A capiocl::serializer::SerializerException is raised if the file cannot be
written, or if the engine cannot be expressed in the requested version.

## Encryption settings

CAPIO-CL stores the settings: encrypting the data is up to the runtime.

```cpp
const auto crypto = engine->getCryptoConfig(path);
if (crypto.isEnabled()) {
    encrypt(crypto.getAlgorithm(), crypto.getBlockSize(), crypto.getKey());
}

engine->setCryptoConfig(path,
                        capiocl::engine::CryptoConfig("aes-256", 4096, "${CAPIO_SECRET_KEY}"));
```

`getKey` and `getAlgorithm` resolve `${NAME}` references against the environment on each call,
and throw `std::invalid_argument` (`ValueError` in Python) if a variable is not set. See
[passing secrets](syntax_v2.md) for the reference syntax.

## Python

The `py_capio_cl` module offers the same operations. Serialization is a module function:

```python
import py_capio_cl

engine = py_capio_cl.Engine()
engine.addProducer("out.dat", "writer")
engine.setCommitRule("out.dat", py_capio_cl.commit_rules.ON_CLOSE)
engine.setCryptoConfig("out.dat", py_capio_cl.CryptoConfig("aes-256", key="${CAPIO_SECRET_KEY}"))

py_capio_cl.serialize(engine, "workflow.yaml")
```
