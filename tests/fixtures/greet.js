// Simple CJS module — sanity check for require, __filename injection, and
// module.exports replacement.
module.exports = function greet(name) {
    return "hello, " + name + " from " + __filename;
};
