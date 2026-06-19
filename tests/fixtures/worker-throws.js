// Worker that throws on load. The main thread should not be affected.
throw new Error("intentional failure on load");
