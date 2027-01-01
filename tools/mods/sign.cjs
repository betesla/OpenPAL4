"use strict";
// Signing keys stay on the author machine; the trust file is supplied separately.
const fs = require("node:fs");
const crypto = require("node:crypto");
const [, , command, file] = process.argv;
if (command === "keygen") {
    const {privateKey} = crypto.generateKeyPairSync("ed25519");
    fs.writeFileSync(file, privateKey.export({format:"pem",type:"pkcs8"}), {mode:0o600, flag:"wx"});
}
const key = crypto.createPrivateKey(fs.readFileSync(file));
if (key.asymmetricKeyType !== "ed25519") throw Error("Expected an Ed25519 key");
if (command === "sign") {
    const body = fs.readFileSync(0);
    process.stdout.write(crypto.sign(null,body,key));
} else if (command === "keygen" || command === "public") {
    const {x} = crypto.createPublicKey(key).export({format:"jwk"});
    console.log(Buffer.from(x,"base64url").toString("hex"));
} else throw Error("sign.cjs keygen|public|sign KEY.pem");
