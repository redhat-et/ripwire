// Tiny fetch/axios client fixture for the B6.3 HTTP-route edge gate (test/routeedgecheck.sh).
import axios from 'axios';

export async function loadUser() {
    return fetch('/users/42');                    // template-path match -> GET /users/{user_id} (get_user)
}

export async function registerUser() {
    return axios.post('/users', {});               // exact literal match -> POST /users (create_user)
}

export async function loadOrder() {
    return axios.get('/orders/7');                  // template-path match -> GET /orders/{order_id} (get_order)
}

export async function loadItem() {
    return fetch('/items/42');                      // AMBIGUOUS shape (matches BOTH item DEFs) -> NO edge
}

export async function loadNothing() {
    return fetch('/does-not-exist');                 // no matching DEF -> unresolved, NO edge
}

export async function loadWidget() {
    return fetch('/widgets/7');                      // matches the JS server DEF in the sibling file -> getWidget
}

export async function loadDynamic(id: string) {
    return fetch(`/users/${id}`);                     // template literal path -> KNOWN LIMITATION, not detected
}

export async function loadGreeting() {
    return fetch('/greet/world');                 // (#448) wordless Hono TS registrar -> getGreeting
}

export async function sendFeedback() {
    return fetch('/feedback', { method: 'POST' }); // (#448) wordless Koa JS registrar -> submitFeedback
}

export async function loadHealth() {
    return fetch('/health');                      // (#942) generic receiver `http` bound to express() -> getHealth
}

export async function sendPing() {
    return axios.post('/ping');                     // (#942) parenthesized handler (pingHandler) -> pingHandler
}

// The near-miss USES below make the negative arms able to fail: each would match a registration the
// server side must NOT have, so a false registration shows up as an edge.
export async function loadDefaults() {
    return fetch('/defaults');                    // Map.get('/defaults', 'fallback') -> NO edge
}

export async function loadCached() {
    return fetch('/cached');                      // (#942) cache = new Map(); cache.get('/cached', fn) -> NO edge
}

export async function loadStatus() {
    return fetch('/status');                      // (#942) http = require('http'); http.get('/status', cb) -> NO edge
}
