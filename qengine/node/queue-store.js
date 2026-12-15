// queue-store.js - the website's waiting line, kept in the QEngine C++ engine
// (Fenwick tree backend, FIFO policy) through the WebAssembly build.
//
// It stores the same person objects the website always used ({ id, name,
// status, joinedAt }) and offers the operations server.js needs.  The engine
// keeps the serving order, so "where am I?" is a Fenwick prefix sum (O(log n))
// instead of a scan, and removing someone from the middle is O(log n) instead
// of shifting the whole array.
//
// If the WebAssembly engine cannot be loaded, it falls back to a plain array so
// the website keeps working exactly as before.

const path = require("path");

const MAX_TOKENS = 1 << 20;           // tokens per engine; the engine is rebuilt (compacted) when they run out
const DEFAULT_SERVICE_SECONDS = 300;  // only used by the engine's own estimates; the website keeps its own

class EngineQueueStore {
    constructor(Module) {
        this.Module = Module;
        this.persons = new Map(); // person id -> person object
        this.tokens = new Map();  // person id -> engine token
        this.engine = this._newEngine();
        this.kind = "qengine (fenwick, FIFO)";
    }

    _newEngine() {
        const e = new this.Module.Engine("fenwick", "FIFO", MAX_TOKENS, DEFAULT_SERVICE_SECONDS);
        if (!e.ok()) throw new Error(e.error());
        return e;
    }

    // Renumbers everyone in their current order on a fresh engine (when tokens run out).
    _compact() {
        const order = this.toArray();
        this.engine.delete();
        this.engine = this._newEngine();
        this.tokens.clear();
        for (const person of order) {
            const r = this.engine.join(person.id, 0, person.joinedAt || 0);
            this.tokens.set(person.id, r.token);
        }
    }

    get length() {
        return this.engine.size();
    }

    // Adds a person at the back of the line.
    push(person) {
        let r = this.engine.join(person.id, 0, person.joinedAt || Date.now());
        if (!r.ok && r.error === "queue is full") {
            this._compact();
            r = this.engine.join(person.id, 0, person.joinedAt || Date.now());
        }
        if (!r.ok) throw new Error("could not join: " + r.error);
        this.persons.set(person.id, person);
        this.tokens.set(person.id, r.token);
        return r.position;
    }

    // The person who will be served next, or undefined.
    first() {
        if (this.length === 0) return undefined;
        const list = this.engine.waiting();
        return list.length ? this.persons.get(list[0].userId) : undefined;
    }

    // Removes and returns the person at the front, or undefined.
    shift() {
        const r = this.engine.serve(Date.now());
        if (!r.ok) return undefined;
        const person = this.persons.get(r.userId);
        this.persons.delete(r.userId);
        this.tokens.delete(r.userId);
        return person;
    }

    // 0-based index of the person in the line, or -1 (like Array.findIndex).
    indexOfId(id) {
        const token = this.tokens.get(id);
        if (token === undefined) return -1;
        const pos = this.engine.position(token);
        return pos > 0 ? pos - 1 : -1;
    }

    // Removes a person from anywhere in the line; returns the person or undefined.
    removeById(id) {
        const token = this.tokens.get(id);
        if (token === undefined || !this.engine.cancel(token, Date.now())) return undefined;
        const person = this.persons.get(id);
        this.persons.delete(id);
        this.tokens.delete(id);
        return person;
    }

    // Everyone, front to back (a new array each time, like the old queue array).
    toArray() {
        return this.engine.waiting().map(e => this.persons.get(e.userId));
    }
}

// The original behaviour: a plain JavaScript array.
class ArrayQueueStore {
    constructor() {
        this.queue = [];
        this.kind = "array (fallback)";
    }
    get length() { return this.queue.length; }
    push(person) { this.queue.push(person); return this.queue.length; }
    first() { return this.queue[0]; }
    shift() { return this.queue.shift(); }
    indexOfId(id) { return this.queue.findIndex(person => person.id === id); }
    removeById(id) {
        const index = this.indexOfId(id);
        return index === -1 ? undefined : this.queue.splice(index, 1)[0];
    }
    toArray() { return this.queue.slice(); }
}

// Resolves to a ready store; never rejects.
async function createQueueStore() {
    try {
        const createQEngine = require(path.join(__dirname, "..", "web", "qengine.js"));
        const Module = await createQEngine();
        return new EngineQueueStore(Module);
    } catch (error) {
        console.error("QEngine could not be loaded, using a plain array instead:", error.message);
        return new ArrayQueueStore();
    }
}

module.exports = { createQueueStore, EngineQueueStore, ArrayQueueStore };
