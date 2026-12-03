// (#964 CodeRabbit) a receiver this file made from a CLIENT (`axios.create()`) is a client whatever its
// name: `api.get('/via-instance', config)` is a request, not a registration.
const axios = require('axios');
const api = axios.create();

function loadViaInstance(config) {
    return api.get('/via-instance', config);
}

module.exports = { loadViaInstance };
