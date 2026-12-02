# CAPIO-CL 2.0 {#md_syntax__v2}

CAPIO-CL V2.0 describes a workflow around its files: each entry of the `graph`
maps a path, or a glob pattern, to the rule that applies to it. Documents can be
written in YAML or JSON. Versions 1.0 and 1.1 keep working, in both formats.

------------------------------------------------------------------------

## 1. Document format

Documents can be written in YAML or JSON, as described in [the language](language.md). In YAML,
quote strings that look like another type, such as `"2.0"` or `"true"`, and patterns starting
with `*`.

## 2. Top level fields

| Field           | Required | Description                                  |
|-----------------|----------|----------------------------------------------|
| `version`       | yes      | `"2.0"`                                      |
| `name`          | yes      | Name of the workflow                         |
| `configuration` | no       | Runtime parameters, see below                |
| `aliases`       | no       | Named groups of paths                        |
| `graph`         | yes      | List of single key mappings: path to rule    |

### configuration

The runtime parameters, which 1.x documents keep in a separate TOML file, can be written in the
document itself. The block is optional, and mirrors the `capiocl` table of the
[TOML configuration](configuration.md): a key such as `capiocl.monitor.mcast.delay_ms` is written
as `delay_ms`, inside `mcast`, inside `monitor`.

```yaml
configuration:
  resolve_path: /data/run-42
  store_all_in_memory: false
  dynamic_api:
    enabled: false
    ip: 224.224.224.3
    port: 11223
  monitor:
    filesystem:
      enabled: true
      metadata_dir: /shared/trusted/run-42
      root: ""
    mcast:
      enabled: true
      delay_ms: 300
      commit: {ip: 224.224.224.1, port: 12345}
      homenode: {ip: 224.224.224.2, port: 12345}
```

```json
"configuration": {
  "resolve_path": "/data/run-42",
  "store_all_in_memory": false,
  "dynamic_api": { "enabled": false, "ip": "224.224.224.3", "port": 11223 },
  "monitor": {
    "filesystem": { "enabled": true, "metadata_dir": "/shared/trusted/run-42", "root": "" },
    "mcast": {
      "enabled": true,
      "delay_ms": 300,
      "commit": { "ip": "224.224.224.1", "port": 12345 },
      "homenode": { "ip": "224.224.224.2", "port": 12345 }
    }
  }
}
```

- A parameter given by the program calling `Parser::parse`, for instance through its own TOML
  file, overrides the one of the document.
- Monitors are disabled unless enabled by the document or by the caller.
- The workflow name is the top level `name`, so there is no `workflow_name`. There is no
  `config_path` either, as the document is already being read.
- Unknown keys and values of the wrong type are rejected. `${NAME}` references are not expanded
  in this block.
- The serializer keeps the block of the parsed document, without `resolve_path`: the paths it
  writes already include the prefix.

@warning A document can enable the [dynamic API](configuration.md), which accepts
unauthenticated rules from the network. Review documents coming from others.

### aliases

```yaml
aliases:
  raw_reads: [data/raw/a.fastq, data/raw/b.fastq]

graph:
  - raw_reads:                # the rule applies to every path of the alias
      type: file
      producers: [sequencer]
  - data/index:
      type: file
      streaming:
        commit: on_file
        file_deps: [raw_reads]
```

```json
"aliases": {
  "raw_reads": ["data/raw/a.fastq", "data/raw/b.fastq"]
},
"graph": [
  { "raw_reads": { "type": "file", "producers": ["sequencer"] } },
  {
    "data/index": {
      "type": "file",
      "streaming": { "commit": "on_file", "file_deps": ["raw_reads"] }
    }
  }
]
```

An alias can be used as a `graph` key or inside `file_deps`. A key or dependency
spelled exactly like an alias name is always read as the alias. Aliases cannot
reference other aliases, and a path cannot get a rule both directly and through
an alias. The serializer keeps the `aliases` block, and writes a rule under the
alias name while all of its paths share the same rule.

## 3. Rules

| Field       | Description                                                  |
|-------------|--------------------------------------------------------------|
| `type`      | `file` or `dir`. Required unless `exclude` is `true`         |
| `exclude`   | `true` to have CAPIO ignore the path                         |
| `producers` | Applications writing the path                                |
| `consumers` | Applications reading the path                                |
| `streaming` | When the path is committed and when consumers may read it    |
| `storage`   | Where and how the path is stored                             |

### streaming

| Field       | Default          | Description                                       |
|-------------|------------------|---------------------------------------------------|
| `commit`    | `on_termination` | `on_close`, `on_close:N`, `on_file`, `n_files`, `on_termination` |
| `file_deps` |                  | Files to wait for. Required with `on_file`        |
| `n_files`   |                  | Directories only. Required with `commit: n_files` |
| `mode`      | `no_update`      | `update` or `no_update`                           |

As in V1.1, the default `mode` of a `streaming` section is `no_update`, while an
entry without a `streaming` section uses `update`.

### storage

| Field       | Default | Description                                             |
|-------------|---------|---------------------------------------------------------|
| `media`     | `fs`    | `memory` or `fs`                                        |
| `permanent` | `false` | Keep the file after the workflow terminates             |
| `crypto`    | `false` | Encryption settings, see below                          |
| `home_node` |         | `create`, or the name of the node to pin the file to    |

`crypto` and `home_node` are stored by the engine and returned to the runtime
(see the [programming guide](programming.md)). CAPIO-CL itself does not encrypt data or
place files.

### crypto

```yaml
crypto:
  algorithm: aes-256        # required
  block_size: 4096          # required, in bytes
  key: ${CAPIO_SECRET_KEY}  # optional
```

```json
"crypto": {
  "algorithm": "aes-256",
  "block_size": 4096,
  "key": "${CAPIO_SECRET_KEY}"
}
```

A `key` written in clear text is accepted, but the parser prints a warning: it
stays readable in the configuration and in any file serialized from it.

`crypto: false` disables encryption. `crypto: aes-256` is a short form using a
block size of 4096 bytes and no key.

## 4. Passing secrets with environment variables

A secret key does not need to be written in a document. Write a `${NAME}` reference instead, and
set the environment variable `NAME` in the process that uses the key:

```yaml
graph:
  - data/raw/reads.fastq:
      type: file
      storage:
        crypto:
          algorithm: aes-256
          block_size: 4096
          key: ${CAPIO_SECRET_KEY}
```

```json
"graph": [
  {
    "data/raw/reads.fastq": {
      "type": "file",
      "storage": {
        "crypto": {
          "algorithm": "aes-256",
          "block_size": 4096,
          "key": "${CAPIO_SECRET_KEY}"
        }
      }
    }
  }
]
```

```bash
export CAPIO_SECRET_KEY="$(cat /run/secrets/capio.key)"
```

The runtime then reads the value with `CryptoConfig::getKey`:

```cpp
const std::string key = engine->getCryptoConfig("data/raw/reads.fastq").getKey();
```

### Rules

| Topic             | Behaviour                                                                          |
|-------------------|------------------------------------------------------------------------------------|
| Where it works    | The `key` and `algorithm` fields of `crypto`. Elsewhere `${NAME}` is plain text    |
| Variable names    | Letters, digits and `_`, not starting with a digit                                 |
| Composition       | Several references and text can be combined. Values are not expanded again         |
| When it is read   | On every call to `getKey` or `getAlgorithm`, not while parsing                     |
| Missing variable  | The call throws `std::invalid_argument` (`ValueError` in Python). Parsing succeeds |
| Malformed `${`    | The parser throws `ParserException`                                                |
| YAML flow style   | Quote the reference: `{key: "${NAME}"}`                                            |

`getRawKey` returns the text as configured. Serialized documents, and rules sent through the
[dynamic API](configuration.md), contain that text and never the value of the variable.

### Keys in clear text

A `key` written in clear text, even partly as in `prefix-${NAME}`, is accepted, but the parser
prints a warning. The text stays readable in the document, in every document serialized from it
and in the rules sent through the dynamic API.

## 5. Example

```yaml
version: "2.0"
name: genomics_pipeline

configuration:
  monitor:
    filesystem:
      enabled: true

graph:
  - data/raw/reads.fastq:
      type: file
      producers: [sequencer]
      consumers: [aligner]
      streaming:
        commit: on_close
        mode: no_update
      storage:
        media: memory
        permanent: true
        crypto:
          algorithm: aes-256
          block_size: 4096
          key: ${CAPIO_SECRET_KEY}
        home_node: create
  - data/qc_reports:
      type: dir
      producers: [qc]
      consumers: [report_builder]
      streaming:
        commit: n_files
        n_files: 10
  - "*.log":
      exclude: true
```

```json
{
  "version": "2.0",
  "name": "genomics_pipeline",
  "configuration": { "monitor": { "filesystem": { "enabled": true } } },
  "graph": [
    {
      "data/raw/reads.fastq": {
        "type": "file",
        "producers": ["sequencer"],
        "consumers": ["aligner"],
        "streaming": { "commit": "on_close", "mode": "no_update" },
        "storage": {
          "media": "memory",
          "permanent": true,
          "crypto": {
            "algorithm": "aes-256",
            "block_size": 4096,
            "key": "${CAPIO_SECRET_KEY}"
          },
          "home_node": "create"
        }
      }
    },
    {
      "data/qc_reports": {
        "type": "dir",
        "producers": ["qc"],
        "consumers": ["report_builder"],
        "streaming": { "commit": "n_files", "n_files": 10 }
      }
    },
    { "*.log": { "exclude": true } }
  ]
}
```

See the complete
[schema](https://github.com/High-Performance-IO/CAPIO-CL/blob/main/schema/v2.json) and
[examples](https://github.com/High-Performance-IO/CAPIO-CL/tree/main/tests/jsons/V2.0).
