// Idle worker — does nothing, just sits in its event loop until
// terminated. Used by test-worker-idle-cpu.sh to verify the worker
// loop doesn't busy-poll.
onmessage = function(args) {
    postMessage({ ack: args[0] });
};
