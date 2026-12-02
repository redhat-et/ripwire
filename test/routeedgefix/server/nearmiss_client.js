// a client call with a string first arg and a function second arg:
// must NOT register a route (axios.get with config callback)
const axios = require('axios');
function fetchData() {
    return axios.get('/api/data', (response) => response.data);
}
// (#942 CodeRabbit) a generic name bound to a MODULE (node's http client) stays a client
const http = require('http');
function pingStatus() {
    return http.get('/status', onStatus);
}
function onStatus(res) {
    return res.statusCode;
}
module.exports = { fetchData, pingStatus };
