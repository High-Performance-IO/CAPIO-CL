# CAPIO-CL 2.0 {#md_syntax__v2}

CAPIO-CL V2.0 describes a workflow around its files: each entry of the `graph`
maps a path, or a glob pattern, to the rule that applies to it. Documents can be
written in YAML or JSON. Versions 1.0 and 1.1 keep working, in both formats.

------------------------------------------------------------------------

## 1. Document format

Documents can be read from YAML or JSON, as described in [the language](language.md). The
serializer always writes YAML. In YAML,
quote strings that look like another type, such as `"2.0"` or `"true"`, and patterns starting
with `*`.

## 2. Top level fields

| Field           | Required | Description                                  |
|-----------------|----------|----------------------------------------------|
| `version`       | yes      | `"2.0"`                                      |
| `name`          | yes      | Name of the workflow                         |
| `configuration` | no       | Path of the TOML runtime configuration file  |
| `aliases`       | no       | Named groups of paths                        |
| `graph`         | yes      | List of single key mappings: path to rule    |

### configuration

The path of the TOML file holding the [runtime parameters](configuration.md), which are kept
apart from the workflow: the document says what the workflow does, the TOML file says how and
where it runs. The key is optional and its value must be a string.

```yaml
configuration: runtime.toml
```

```json
"configuration": "runtime.toml"
```

- Without it, the default runtime parameters are used.
- Parameters given by the program calling `Parser::parse`, as keys and values in its
  `CapioClConfiguration`, override those of the file.
- The `name` of the document wins over a `workflow_name` of the file. Only the program
  calling `Parser::parse` overrides it.
- A file which cannot be read is an error, unless the program sets `capiocl.load_configuration_file`
  to `false`: a tool which only reads documents, like `capiocl-utils`, does not need it.
- The serializer writes the key back, so a document keeps it when it is written again.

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
| `home_node` |         | `create`, or the name of the node to pin the file to    |

`home_node` is stored by the engine and returned to the runtime
(see the [programming guide](programming.md)). CAPIO-CL itself does not place files.

## 4. Example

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
