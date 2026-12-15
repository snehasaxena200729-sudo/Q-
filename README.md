# Q-
Q – QR-based queue management system that allows customers to scan a QR code, join a virtual queue, and track their position in real time without standing in long lines. Q aims to improve customer experiences and help businesses manage queues efficiently. Tech Stack: HTML, CSS, JavaScript, Node.js, Express.js. 

## QEngine

The waiting line is kept by [QEngine](qengine/README.md), a C++17 queue engine on
interchangeable data structures (Fenwick tree, segment tree, hash map, heap and
more) with a FAIR priority policy, tests and a benchmark. The website loads it
through WebAssembly; a live presentation page is at `/qengine/web/index.html`
when the server is running.

## Running it

Locally: `npm install`, then `node server.js`, and open <http://localhost:3000>.
The pages are in `public/`.

On Vercel: import the repository at <https://vercel.com/new> (no settings to
change). Vercel serves `public/` from its CDN and runs the exported Express app
in `server.js` as a function. The queue is kept in memory, so on Vercel it can
reset when a new copy of the function starts, and the history file is not saved.
For a queue that never resets, use a host that keeps one server running (for
example Render or Railway).

