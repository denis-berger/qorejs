#!/usr/bin/env qorejs
// Demonstrates the CommonJS-style require() loader.
//  - relative .js resolution
//  - .json files parse to objects
//  - cache: a second require() of the same path returns the same exports
const greeter = require("./lib/greeter.js");
const pkg     = require("./lib/pkg.json");

console.log(greeter.greet("qorejs"));
console.log("pkg:", JSON.stringify(pkg));

const again = require("./lib/greeter.js");
console.log("cached same instance:", again === greeter);
