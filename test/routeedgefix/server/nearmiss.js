// (#448) near-miss: a leading-'/' first argument on a framework-free `.get` with a NON-function
// second argument — a settings lookup, not a route registration. Must register nothing.
const settings = new Map();

function readSetting(key) {
    return settings.get('/defaults', 'fallback');
}

// (#942 CodeRabbit) a receiver this file bound to `new Map()` is a store, never a router, even with a
// function-valued last argument.
const cache = new Map();

function readCached() {
    return cache.get('/cached', computeDefault);
}

function computeDefault() {
    return 0;
}

module.exports = { readSetting, readCached };
