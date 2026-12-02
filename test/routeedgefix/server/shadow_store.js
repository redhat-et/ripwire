// (#966 CodeRabbit) a PARAMETER shadows the outer Map: inside mount(), `cache` is whatever the caller
// passed (a router), so the outer `new Map()` does not suppress /mounted.
const cache = new Map();

function mount(cache) {
    cache.get('/mounted', onMounted);
}

function onMounted(req, res) {
    res.send('mounted');
}

module.exports = { mount, cache };
