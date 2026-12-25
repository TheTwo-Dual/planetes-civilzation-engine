# Script hooks

This directory is the optional hook discovery path:

- `data/scripts/hooks/<hook_name>.txt`
- `Civilization/data/scripts/hooks/<hook_name>.txt`

It is empty by default. The bundled example hooks live in `examples/` and are
not loaded automatically.

To enable an example hook for a run, point `CIV_HOOKS_PATH` at the directory
containing the hook files, for example:

```bash
cd Civilization
CIV_HOOKS_PATH=data/scripts/hooks/examples ./build/civsim 12345 500
```

Or copy selected examples into this directory. Hook names are fixed by the
engine; see `docs/mods-tutorial.md` for the available trigger points.
