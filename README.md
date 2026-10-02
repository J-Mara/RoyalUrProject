# RoyalUrProject

Computing the optimal strategy for the Royal Game of Ur (Finkel rules) from first principles.

See [CLAUDE.md](CLAUDE.md) for the exact rules and project conventions.

```bash
make        # build
make test   # run tests
```

Practice against a bot (needs the solved values in `data/`, from `./build/ur solve 7`):

```bash
./build/ur serve      # then open http://localhost:8765
```
