# CAPIO-CL 1.1 {#md_syntax__v1__1}

Version 1.1 is [version 1.0](syntax_v1.md) with two additional fields. All other sections are
unchanged. New documents should use [version 2.0](syntax_v2.md).

| Field           | Required | Type   | Purpose                                |
|-----------------|----------|--------|----------------------------------------|
| `version`       | yes      | number | Must be `1.1`                          |
| `configuration` | no       | string | TOML file with runtime parameters      |

## Example

```yaml
version: 1.1
name: my_workflow
configuration: engine-config.toml
IO_Graph:
  - name: writer
    input_stream: []
    output_stream: [file0.dat]
```

```json
{
  "version": 1.1,
  "name": "my_workflow",
  "configuration": "engine-config.toml",
  "IO_Graph": [
    {
      "name": "writer",
      "input_stream": [],
      "output_stream": ["file0.dat"]
    }
  ]
}
```

## configuration

The field names a [TOML configuration file](configuration.md).

@note `Parser::parse` uses the configuration passed to it, and does not load this file.
