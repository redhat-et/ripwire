// (#966 CodeRabbit) a PARAMETER shadows the outer server: inside configure(), `http` is whatever the
// caller passed, so the generic client-sounding name decides (a client). Only /outer registers.
const express = require('express');
const http = express();

http.get('/outer', getOuter);

function configure(http) {
    return http.get('/shadowed', onShadowed);
}

function getOuter(req, res) {
    res.send('outer');
}

function onShadowed(res) {
    return res.statusCode;
}

module.exports = { configure };
