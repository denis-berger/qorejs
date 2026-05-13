// CommonJS module. `module.exports` is populated, then re-imported by
// require-demo.js. __filename and __dirname are injected by the loader.
function greet(name) {
    return `hello, ${name}! (from ${__filename})`;
}

module.exports = { greet };
