# Switch HTTPS roots

PEM public roots only. The legacy TrustAsia and ISRG X2 certificates are from the Mozilla CA collection
([curl extract, 2026-12-03](https://curl.se/ca/cacert-2026-12-03.pem),
SHA-256 `e356a5219f234da64b8589947e3a6f1ed9fc0906358c8d354d804bf3c0ff2f12`,
[MPL 2.0](https://www.mozilla.org/MPL/2.0/)). Fingerprints below refer to DER.

| Service | CA | SHA-256 |
| --- | --- | --- |
| gitee.com, raw.giteeusercontent.com, foruda.gitee.com | TrustAsia TLS RSA Root CA | 06c08d7dafd876971eb1124fe67f847ec0c7a158d3ea53cbe940e2ea9791f4c3 |
| cnb.cool, asset.cnb.cool | DigiCert Global Root G2 | cb3ccbb76031e5e0138f8dd39a23f9de47ffc35e43c1144cea27d46a5ab1cb5f |
| raw.githubusercontent.com, release-assets.githubusercontent.com, objects.githubusercontent.com | ISRG Root X1 | 96bcec06264976f37460779acf28c5a7cfe8a3c0aae11a8ffcee05c0bddf08c6 |
| github.com, pal4.pal4funs.top | ISRG Root X2 | 69729b8e15a86efc177a57afb7171dfc64add28c2fca8cf1507e34453ccb1470 |

libnx curl 7.69.1 imports a single PEM from CURLOPT_CAINFO. Do not concatenate
a desktop CA bundle, download trust roots at runtime, or disable peer/host checks.
On rotation validate each hostname with SNI against the replacement Mozilla
root in isolation, update the fingerprints and release a new NRO before cutover.
