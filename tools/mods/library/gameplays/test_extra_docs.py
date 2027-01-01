"""Negative tests; no source packages or network required."""
import unittest
from extra_docs import name,validate


class DocumentPolicy(unittest.TestCase):
    def test_names(self):
        self.assertEqual(name("第一册/附件 1.txt"),".txt")
        for bad in ("../x.doc", "/z.doc", "a//b.txt", "t./x.txt", "x/ /a.txt",
                    "D:/x.pdf", "q/CON.txt", "a\\b.doc", "a:b.pdf", "r.docx.exe",
                    "x.docx:alt.txt", "x\u202e.pdf", "z.LNK", "installer.dll"):
            with self.subTest(path=bad),self.assertRaises(ValueError):
                name(bad)

    def test_content(self):
        for ext,b in [(".txt",b"MZ"),(".pdf",b"%PDF-1.5\n/JavaScript"),
                      (".doc",bytes.fromhex("d0cf11e0a1b11ae1")+"Macros".encode("utf-16le"))]:
            with self.subTest(ext=ext),self.assertRaises(ValueError):
                validate(ext,b)


if __name__=="__main__":
    unittest.main()
