"use strict";
// Verify detached Ed25519 signatures over exact bytes with Node's crypto API.
const crypto = require("node:crypto"), fs = require("node:fs");
try {
    const [key, signature] = process.argv.slice(2);
    if (!/^[0-9a-f]{64}$/.test(key) || !/^[0-9a-f]{128}$/.test(signature)) throw Error("invalid key or signature");
    const publicKey = crypto.createPublicKey({key:{kty:"OKP", crv:"Ed25519", x:Buffer.from(key,"hex").toString("base64url")}, format:"jwk"});
    process.exitCode = crypto.verify(null, fs.readFileSync(0), publicKey, Buffer.from(signature,"hex")) ? 0 : 1;
} catch (_) { process.exitCode = 1; }
