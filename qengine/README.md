# QEngine

A queue engine written in C++17 on interchangeable data structures, plus a
benchmark and fairness study. It answers the two questions people in a queue
care about, "where am I?" and "how long will it take?", and it is what the Q
website (`../server.js`) now uses to keep its waiting line.

## What is inside

| Part | Files |
|---|---|
| One person, the policies, `BOOST = {0, 16, 64, 256}` | `include/entry.h` |
| `orderLess()`: the single rule for who is served first | `include/order.h` |
| `QueueBackend` (abstract interface) and `makeBackend()` factory | `include/backend.h`, `src/backends/factory.cpp` |
| The eleven backends | `src/backends/*.cpp` |
| Hand-written hash map, node pool, Fenwick tree, segment tree | `src/ds/` |
| (token, priority) → index mapping used by the trees | `src/backends/order_index.h` |
| `QueueEngine` and `QueueManager` | `include/engine.h`, `src/engine/queue_engine.cpp` |
| Command-line demo and its script | `src/app/demo.cpp`, `src/app/demo_script.txt` |
| 17 unit tests, differential test | `tests/test_structures.cpp`, `tests/test_differential.cpp` |
| Benchmark (6 workloads), report and charts | `bench/bench.cpp`, `tools/report.py`, `tools/plot.py` |
| WebAssembly build: presentation page and the website's engine | `web/bindings.cpp`, `web/qengine.js`, `web/index.html`, `node/queue-store.js` |

### Backends

`reference` (unsorted, scans everything; the test oracle), `array`, `circular`
(fixed ring), `circular_grow`, `linked_list`, `linked_list_pool`, `hash_dll`,
`hash_dll_pool`, `heap`, `fenwick`, `segtree`. Costs (n people waiting, B = 256, P = 4):

| Backend | Join (FIFO) | Join (FAIR) | Serve | Cancel | Find | Position |
|---|---|---|---|---|---|---|
| array | O(1)* | O(n) | O(n) | O(n) | O(n) | O(n) |
| circular | O(1) | O(min(n, B)) | O(1) | O(n) | O(P log n) | O(P log n) |
| linked_list | O(1) | O(n) | O(1) | O(n) | O(n) | O(n) |
| hash_dll | O(1)* | O(min(n, B)) | O(1) | O(1)* | O(1)* | O(n) |
| heap | O(log n) | O(log n) | O(log n) | O(log n) | O(1)* | O(n) |
| fenwick | O(log n) | O(log n) | O(log n) | O(log n) | O(1) | O(log n) |
| segtree | O(log n) | O(log n) | O(log n) | O(log n) | O(1) | O(log n) |

The Fenwick and segment trees are sized once for a maximum number of tokens and
do not support STRICT (the factory refuses that combination).

### Policies

* **FIFO**: first come, first served.
* **STRICT**: highest priority first. Kept to show that it starves normal users.
* **FAIR** (default): `key = token − BOOST[p]`, smaller keys first. A normal user
  is overtaken at most 256 times and a priority-3 user never. The engine shows
  this as a worst-case wait: `(position + 256 − BOOST[p]) × average service time`.

## Build and run

Needs a C++17 compiler, `make` and Python 3 (with matplotlib for the charts).

```
make                 # build everything into build/
make test            # 17 unit tests + differential test (28 runs x 200,000 operations)
make asan            # the tests with AddressSanitizer and UBSan
make demo            # interactive demo (fenwick backend, FAIR policy)
make demo-script     # the demo on src/app/demo_script.txt
make bench           # full benchmark -> results/ (1,000 to 1,000,000 people; 20-40 minutes)
make bench-quick     # smaller benchmark (up to 100,000 people, 1 repetition; a few minutes)
make report          # results/report_<stamp>.md from the newest benchmark
make plots           # results/plots_<stamp>/*.png
make wasm            # rebuild web/qengine.js and copy the page to ../public/qengine/web (needs em++)
```

`results/` holds one quick run (`make bench-quick`) made on a Linux x86-64 cloud
machine, so the numbers differ from a full run on another computer; the machine
is described in `results/machine_<stamp>.txt`.

## Presentation page

Start the website (`npm install && node server.js` in the repository root) and
open <http://localhost:3000/qengine/web/index.html>. The website serves the copy in
`../public/qengine/web/`, which `make wasm` keeps up to date. The page runs the same C++
engine in the browser: a live queue on any backend and policy, a position-query
race between the structures, and the FAIR vs STRICT starvation demo.

## How the website uses it

`node/queue-store.js` loads `web/qengine.js` and keeps the website's waiting line
in a `fenwick` engine under FIFO. Every API route returns exactly what it did
before; positions and removals from the middle now cost O(log n) instead of a
scan. If the WebAssembly file cannot be loaded, the store falls back to the
original plain array and logs a message.
