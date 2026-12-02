// (#964 CodeRabbit) an EXPORTED declaration binds like an unexported one: `export const http = express()`
// makes a server, so its registration counts.
import express from 'express';
export const http = express();

http.get('/exported', getExported);

function getExported(req, res) {
    res.send('exported');
}
