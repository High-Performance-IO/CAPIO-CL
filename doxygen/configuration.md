# Runtime configuration {#md_configuration}

The behaviour of the library at run time is set by a TOML file, loaded into a
capiocl::configuration::CapioClConfiguration. It is distinct from the CAPIO-CL document: the TOML
file selects the document, the monitor backends, the metadata storage and the dynamic API.

A CAPIO-CL document names its TOML file with the `configuration` key (see [2.0](syntax_v2.md)).
Parameters provided by the program override it.

## Loading a configuration

```cpp
capiocl::configuration::CapioClConfiguration config;
config.load("runtime.toml");
std::unique_ptr<capiocl::engine::Engine> engine(capiocl::parser::Parser::parse(config));
```

```python
import py_capio_cl

config = py_capio_cl.CapioClConfiguration()
config.load("runtime.toml")
engine = py_capio_cl.Parser.parse(config)
```

A configuration can also be built from a map of flattened keys to strings, such as
`{"capiocl.monitor.filesystem.enabled": "true"}`. An engine that already exists loads a file with
`Engine::loadConfiguration`.

## Complete example

```toml
[capiocl]
workflow_name = "my-workflow"
config_path = "workflow.yaml"
resolve_path = "/data/run-42"
store_all_in_memory = false

[capiocl.dynamic_api]
enabled = false
ip = "224.224.224.3"
port = 11223

[capiocl.monitor.filesystem]
enabled = true
metadata_dir = "/shared/trusted/run-42"

[capiocl.monitor.mcast]
enabled = false
delay_ms = 300

[capiocl.monitor.mcast.commit]
ip = "224.224.224.1"
port = 12345

[capiocl.monitor.mcast.homenode]
ip = "224.224.224.2"
port = 12345
```

Booleans must be unquoted `true` or `false`, and ports and delays must be integers. All options
live under the `capiocl` table: other tables may share the file and are ignored, as are unknown
keys.

## Options

### General

| Key                           | Type    | Default                        | Description                                            |
|-------------------------------|---------|--------------------------------|--------------------------------------------------------|
| `capiocl.workflow_name`       | string  | `name` of the document, or `CAPIO` | Overrides the workflow name                        |
| `capiocl.config_path`         | path    | empty                          | Document to parse. If empty, the engine starts empty   |
| `capiocl.resolve_path`        | path    | empty                          | Prefix of the relative paths of the document           |
| `capiocl.store_all_in_memory` | boolean | `false`                        | Store every path in memory                             |

### Dynamic API

| Key                           | Type    | Default         | Description                        |
|-------------------------------|---------|-----------------|------------------------------------|
| `capiocl.dynamic_api.enabled` | boolean | `false`         | Listen for rules sent at run time  |
| `capiocl.dynamic_api.ip`      | string  | `224.224.224.3` | Multicast group                    |
| `capiocl.dynamic_api.port`    | integer | `11223`         | UDP port                           |

### Monitors

| Key                                       | Type    | Default         | Description                                    |
|-------------------------------------------|---------|-----------------|------------------------------------------------|
| `capiocl.monitor.filesystem.enabled`      | boolean | `false`         | Commit and home node tokens on the file system |
| `capiocl.monitor.filesystem.metadata_dir` | path    | empty           | Directory of the persistent close counters     |
| `capiocl.monitor.filesystem.root`         | path    | empty           | Real directory of the virtual `/`              |
| `capiocl.monitor.mcast.enabled`           | boolean | `false`         | Commit and home node propagation by multicast  |
| `capiocl.monitor.mcast.delay_ms`          | integer | `300`           | Delay before multicast status operations       |
| `capiocl.monitor.mcast.commit.ip`         | string  | `224.224.224.1` | Multicast group of the commit state            |
| `capiocl.monitor.mcast.commit.port`       | integer | `12345`         | UDP port of the commit state                   |
| `capiocl.monitor.mcast.homenode.ip`       | string  | `224.224.224.2` | Multicast group of the home node state         |
| `capiocl.monitor.mcast.homenode.port`     | integer | `12345`         | UDP port of the home node state                |

@note The defaults above apply to a configuration you provide. The built-in configuration, used
by `Engine()` and `CapioClConfiguration::loadDefaults`, enables both monitors. Set the two
`enabled` keys explicitly in deployed files.

## Filesystem metadata

`capiocl.monitor.filesystem.metadata_dir` is required only when an `on_close` rule commits after
more than one close. It must name a trusted directory, not writable by attackers and unique to
the workflow run. CAPIO-CL creates and owns a `capiocl` subdirectory in it. Producers running in
several processes or nodes must share it through a storage with coherent atomic exclusive file
creation, rename and unlink.

## Multicast

Engines exchange commits, close counts and home nodes only with engines of the same workflow name. Two runs of one
workflow at the same time need different names (`capiocl.workflow_name`), or different multicast groups or ports. All
the engines of a workflow must have the same version of CAPIO-CL: versions up to 2.2.0 send messages without the name.

## Virtual paths

When `capiocl.monitor.filesystem.root` is set, the paths given to the filesystem monitor are
virtual: `/` is that directory, so the token of `/d/f` is `<root>/d/.f.commit`. Close counters
stay keyed by the virtual path, so programs seeing one shared directory under different mount
points share tokens and counters. The multicast monitor ignores this option. A program that
learns the root only after creating its engine can start the monitor then, with
`Engine::startFileSystemMonitor`.

## Dynamic API

With `capiocl.dynamic_api.enabled`, the engine receives rules as UDP datagrams on the configured
multicast group. Each datagram is a JSON object with three strings:

| Field           | Content                                                        |
|-----------------|----------------------------------------------------------------|
| `workflow_name` | Datagrams for other workflows are ignored                      |
| `path`          | Path or pattern the rule applies to                            |
| `CapioClEntry`  | The rule, as produced by `CapioCLEntry::toJson`                |

A rule for a known path is merged into its entry.

@warning Datagrams are neither authenticated nor encrypted. Enable this API only on a trusted
network.
