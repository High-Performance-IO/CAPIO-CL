# The CAPIO-CL language {#md_language}

A CAPIO-CL document describes one workflow. Three versions of the language are supported:

| Version | Formats    | Organised around            | Reference                          |
|---------|------------|-----------------------------|------------------------------------|
| 2.0     | YAML, JSON | Files and their rules       | @subpage md_syntax__v2             |
| 1.1     | YAML, JSON | Applications and their I/O  | @subpage md_syntax__v1__1          |
| 1.0     | YAML, JSON | Applications and their I/O  | @subpage md_syntax__v1             |

Use version 2.0 for new documents. The parser reads the `version` field to choose the version,
and treats a document without it as 1.0.

## File formats

`.yaml` and `.yml` files are read as YAML. For any other extension, including `.json`, a document
starting with `{` or `/` is read as JSON, otherwise as YAML. Unquoted YAML scalars are typed according to the YAML 1.2 core schema.

The serializer writes 2.0 documents as YAML only, whatever the extension; 1.0 and 1.1 documents are
written as JSON.

## Migrating from 1.x to 2.0

| In 1.x                                  | In 2.0                                           |
|-----------------------------------------|--------------------------------------------------|
| `IO_Graph[].output_stream`              | `producers` of a rule                            |
| `IO_Graph[].input_stream`               | `consumers` of a rule                            |
| `streaming[].name`, `streaming[].dirname` | the key of a `graph` item, with `type`         |
| `streaming[].committed`                 | `streaming.commit`                               |
| `on_n_files`                            | `n_files`                                        |
| `permanent` list                        | `storage.permanent`                              |
| `exclude` list                          | `exclude: true`                                  |
| `storage.memory`, `storage.fs` lists    | `storage.media`                                  |
| `aliases` list of `group_name`, `files` | `aliases` mapping of name to paths               |
| `configuration: file.toml` (1.1)        | `configuration: file.toml`, unchanged            |

A document can also be converted with the library: parse it, then write it with
`Serializer::dump`, which produces 2.0 by default. Comments and the `configuration` key of a 1.1
document are not carried over: add it again by hand.
