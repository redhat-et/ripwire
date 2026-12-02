// (#942 CodeRabbit) a generic, client-sounding receiver name that THIS file bound to a server: its
// registrations count. What decides is the binding (`= express()`), not the name `http`.
const express = require('express');
const http = express();

http.get('/health', getHealth);
http.post('/ping', (pingHandler));       // a parenthesized handler is still a handler

function getHealth(req, res) {
    res.send('ok');
}

function pingHandler(req, res) {
    res.send('pong');
}

module.exports = http;
