# CAPIO-CL 1.0 {#md_syntax__v1}

A CAPIO-CL 1.0 document is a single object organised around the applications of a workflow. New
documents should use [version 2.0](syntax_v2.md).

## 1. Top level sections

| Section              | Required | Purpose                                               |
|----------------------|----------|-------------------------------------------------------|
| `name`               | yes      | Identifies the workflow                               |
| `IO_Graph`           | yes      | Data exchanged by each application                    |
| `permanent`          | no       | Paths to keep when the workflow ends                  |
| `exclude`            | no       | Paths CAPIO-CL must ignore                            |
| `storage`            | no       | Paths stored in memory or on the file system          |
| `aliases`            | no       | Accepted, but ignored by this library                 |
| `home_node_policies` | no       | Accepted, but ignored by this library                 |

@warning `aliases` and `home_node_policies` are validated but have no effect: a name of an alias
used elsewhere in a 1.x document is read as a literal path. Aliases work in
[version 2.0](syntax_v2.md).

## 2. IO_Graph

Each item of `IO_Graph` describes one application.

| Key             | Required | Description                             |
|-----------------|----------|-----------------------------------------|
| `name`          | yes      | Application name                        |
| `input_stream`  | yes      | Paths it reads. May be empty            |
| `output_stream` | yes      | Paths it writes. May be empty           |
| `streaming`     | no       | Commit and firing rules of the paths    |

### Streaming rules

A streaming rule applies either to files, listed in `name`, or to directories, listed in
`dirname`.

| Key         | Default          | Description                                                        |
|-------------|------------------|--------------------------------------------------------------------|
| `committed` | `on_termination` | `on_termination`, `on_close`, `on_close:N`, `on_file`; directories also `on_n_files` |
| `mode`      | `no_update`      | `update` or `no_update`                                            |
| `file_deps` |                  | Paths to wait for. Required with `on_file`                         |
| `n_files`   |                  | Number of files of a directory. Required with `on_n_files`         |

A path without a streaming rule is committed on termination, with mode `update`. The meaning of
the rules is described in [semantics](semantics.md).

## 3. permanent and exclude

Both are lists of paths or glob patterns:

```yaml
permanent: [output.dat]
exclude: ["*.tmp", "*~"]
```

```json
"permanent": ["output.dat"],
"exclude": ["*.tmp", "*~"]
```

## 4. storage

```yaml
storage:
  memory: [file0.dat]
  fs: [output.dat]
```

```json
"storage": {
  "memory": ["file0.dat"],
  "fs": ["output.dat"]
}
```

@note Unlike the other sections, the paths of `storage` are not prefixed with
`capiocl.resolve_path`.

## 5. Complete example

```yaml
name: my_workflow

IO_Graph:
  - name: writer
    input_stream: []
    output_stream: [file0.dat, file1.dat, file2.dat, dir]
    streaming:
      - { name: [file0.dat], committed: on_termination, mode: update }
      - { name: [file1.dat], committed: "on_close:10", mode: no_update }
      - { name: [file2.dat], committed: on_file, file_deps: [file0.dat] }
      - { dirname: [dir], committed: on_n_files, n_files: 1000 }
  - name: reader
    input_stream: [file0.dat, file1.dat, file2.dat, dir]
    output_stream: []

permanent: [file0.dat]
exclude: ["*.tmp"]
storage:
  memory: [file1.dat]
  fs: [file0.dat]
```

```json
{
  "name": "my_workflow",
  "IO_Graph": [
    {
      "name": "writer",
      "input_stream": [],
      "output_stream": ["file0.dat", "file1.dat", "file2.dat", "dir"],
      "streaming": [
        { "name": ["file0.dat"], "committed": "on_termination", "mode": "update" },
        { "name": ["file1.dat"], "committed": "on_close:10", "mode": "no_update" },
        { "name": ["file2.dat"], "committed": "on_file", "file_deps": ["file0.dat"] },
        { "dirname": ["dir"], "committed": "on_n_files", "n_files": 1000 }
      ]
    },
    {
      "name": "reader",
      "input_stream": ["file0.dat", "file1.dat", "file2.dat", "dir"],
      "output_stream": []
    }
  ],
  "permanent": ["file0.dat"],
  "exclude": ["*.tmp"],
  "storage": { "memory": ["file1.dat"], "fs": ["file0.dat"] }
}
```

## 6. Overlapping patterns

When several glob patterns match a path, the longest one provides its rule. Avoid overlapping
patterns with conflicting rules, such as `file*` and `*.dat`.
