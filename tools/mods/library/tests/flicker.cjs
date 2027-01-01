// Run the actual portable hook handlers, not a second implementation.
// The host tests must separately verify both the bindings and the player.
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");
const assert = require("node:assert/strict");
const ts = require("typescript");
const source = fs.readFileSync(path.join(__dirname, "../aither.flicker_fix/src/main.ts"), "utf8");
const js = ts.transpileModule(source, { compilerOptions: { target: ts.ScriptTarget.ES2020 } });
const taps = [];
let success;
const current = vm.createContext({
    modFrame(token, cmd) {
        if (cmd.op === "result") {
            assert.equal(token, 3);
            return success;
        }
        assert.equal(token, 2);
        taps.push(cmd.op);
        if (cmd.op === "next" && success !== undefined)
            assert.equal(current.completed(3), 3);
    }
});
vm.runInContext(js.outputText, current);
const open = () => assert.equal(current.begin(1), 1);
function present(result, expected) {
    success = result;
    assert.equal(current.present(2), 2);
    assert.deepEqual(taps.splice(0), [expected]);
}
assert.equal(current.init(), 0);
present(undefined, "next"); // no normal draw or device submit
open();
present(false, "next");     // failed submit must not eliminate a retry
present(true, "next");
present(undefined, "return");
present(undefined, "next"); // consumes once, never suppresses permanently
open();
present(true, "next");
open();
present(true, "next");      // rendering a new frame wins over last submit
assert.equal(current.init(), 0);
present(true, "next");      // generation switch
console.log("PASS portable frame guard: success, failure, no drawing, reload");
