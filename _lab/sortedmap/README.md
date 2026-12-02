# _lab/sortedmap

Manual smoke module for ordered maps and ordered indexes backed by
[`golang.org/x/exp/collection/sorted.Map`](https://pkg.go.dev/golang.org/x/exp/collection/sorted#Map)
(plugin opt `sortedmap=true`). Not wired into `make.py` or CI. Lives under `_lab/`
alongside the other experiments.

Default codegen (no `sortedmap`) still uses `pkg/treemap` and stays compatible
with Go 1.24. This module needs Go 1.27+.

Protos are **not** copied here: [`buf.gen.yaml`](buf.gen.yaml) `inputs` points at
`../../test/proto/{item,common,index,test}_conf.proto` and managed mode overrides
`go_package` to this module.

## Prerequisites

- Go 1.27+
- [buf](https://buf.build/) CLI

## Generate

```bash
cd _lab/sortedmap
buf generate
```

Regenerates `protoconf/*.pb.go` (gitignored) and `protoconf/loader/*.pc.go`.

## Test

```bash
cd _lab/sortedmap
go test ./...
```

Uses JSON fixtures under `../../test/testdata/conf/`.
