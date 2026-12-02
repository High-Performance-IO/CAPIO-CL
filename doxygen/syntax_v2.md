# CAPIO-CL V2.0 Language Specification

CAPIO-CL V2.0 describes a workflow around its files: each entry of the `graph`
maps a path, or a glob pattern, to the rule that applies to it. Documents can be
written in YAML or JSON. Versions 1.0 and 1.1 keep working, in both formats.

------------------------------------------------------------------------

## 1. Document format

The format is chosen by the file extension: `.yaml` and `.yml` are read as YAML,
`.json` as JSON. For other extensions, a document starting with `{` or `/` is
read as JSON, otherwise as YAML. Unquoted YAML scalars are typed according to the
YAML 1.2 core schema: quote strings such as `"true"` or `"123"`. Patterns
starting with `*` must be quoted.

## 2. Top level fields

| Field           | Required | Description                                  |
|-----------------|----------|----------------------------------------------|
| `version`       | yes      | `"2.0"`                                      |
| `name`          | yes      | Name of the workflow                         |
| `configuration` | no       | TOML file with runtime parameters            |
| `aliases`       | no       | Named groups of paths                        |
| `graph`         | yes      | List of single key mappings: path to rule    |

Like in V1.1, `configuration` is not loaded when the engine is built with
`Parser::parse`, which uses the configuration passed to it.

### aliases

``` yaml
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
(`getCryptoConfig`, `getHomeNodePolicy`). CAPIO-CL itself does not encrypt data or
place files.

### crypto

``` yaml
crypto:
  algorithm: aes-256        # required
  block_size: 4096          # required, in bytes
  key: ${CAPIO_SECRET_KEY}  # optional
```

A `key` written in clear text is accepted, but the parser prints a warning: it
stays readable in the configuration and in any file serialized from it.

`crypto: false` disables encryption. `crypto: aes-256` is a short form using a
block size of 4096 bytes and no key.

## 4. Environment variables

The `algorithm` and `key` fields of `crypto` may contain `${NAME}` references.
They are stored as written and resolved from the environment of the process each
time `CryptoConfig::getKey` or `CryptoConfig::getAlgorithm` is called, which fails
if a variable is not set. `getRawKey` and `getRawAlgorithm` return the text as
configured.
Serialized configurations contain the references, never their values. Inside a
YAML flow mapping, quote the reference: `{key: "${NAME}"}`.

## 5. API

``` c++
const auto crypto = engine->getCryptoConfig("data/raw/reads.fastq");
if (crypto.isEnabled()) {
    encrypt(crypto.getAlgorithm(), crypto.getBlockSize(), crypto.getKey());
}
```

`CryptoConfig` is read only. To change the settings of a path, build a new one and
pass it to `Engine::setCryptoConfig`.

`Serializer::dump` writes V2.0 unless another version is requested.

## 6. Example

``` yaml
version: "2.0"
name: genomics_pipeline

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

The complete schema is in `schema/v2.json`. Complete examples are in
`tests/jsons/V2.0/`.
