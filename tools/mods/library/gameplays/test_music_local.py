"""No network, recordings, valid audio frames, player, or genuine MOD packages."""
import io
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import zipfile

from cryptography.hazmat.primitives.asymmetric import ec,utils
from cryptography.hazmat.primitives.hashes import SHA256
import music_local as m


def encode(d):
    return json.dumps(d,ensure_ascii=False).encode()


class Tests(unittest.TestCase):
    def setUp(self):
        temp=TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder=Path(temp.name)
        self.rows,self.index=m.catalog()
        self.row=dict(self.rows[m.MERGED])
        self.private=ec.generate_private_key(ec.SECP256R1())
        numbers=self.private.public_key().public_numbers()
        self.public=f"{numbers.x:064x}{numbers.y:064x}"
        self.path="gamedata/Music/Test.mp3"
        self.zeros=bytes(8192)
        self.manifest=dict(schema=1,id=m.MERGED,version=self.row["version"],name=self.row["name"],
            author="unrelated test key",description="silent test bytes",kind="content",public_key=self.public,
            supports=["pal4_rw_11"],homepage=self.row["homepage"],update_url=self.row["update_url"],
            files=[dict(path=self.path,size=len(self.zeros),sha256=m.sha(self.zeros))])

    def sign(self,data):
        r,s=utils.decode_dss_signature(self.private.sign(data,ec.ECDSA(SHA256())))
        return r.to_bytes(32,"big")+s.to_bytes(32,"big")

    def bundle(self,extra=None,damage=False):
        data=encode(self.manifest)
        signature=self.sign(data)
        raw=io.BytesIO()
        with zipfile.ZipFile(raw,"w") as zip:
            zip.writestr("mod.json",data)
            zip.writestr("mod.sig",bytes(64) if damage else signature)
            zip.writestr(self.path,self.zeros)
            if extra:zip.writestr(extra,bytes(10))
        blob=raw.getvalue()
        feed={k:self.manifest[k] for k in ("schema","id","name","version","author","description","homepage","public_key")}
        feed.update(size=len(blob),sha256=m.sha(blob),url=self.row["homepage"]+"/-/git/raw/main/packages/"+
                    self.row["id"]+"-"+self.row["version"]+".p4mod.zip")
        return zipfile.ZipFile(io.BytesIO(blob)),feed

    def test_catalog(self):
        self.assertEqual(set(self.rows),set(m.FOLLOW)|{m.MERGED})
        self.assertEqual(self.rows[m.MERGED]["size"],174590700)
        self.assertEqual(len(m.KEY),128)
        self.assertNotEqual(self.public,m.KEY)
        for key in self.rows:
            self.assertEqual(self.rows[key]["kind"],"music-excluded")

    def test_no_credential_override(self):
        z,feed=self.bundle()
        raw=encode(feed)
        # Even genuine P-256 signatures by another key must fail, independently of size.
        with z, self.assertRaisesRegex(ValueError,"untrusted signature"):
            m.feed_record(dict(self.row,size=feed["size"]),raw,self.sign(raw))
        with self.assertRaisesRegex(ValueError,"untrusted signature"):
            m.authenticate(encode(self.manifest),self.sign(encode(self.manifest)))

    def test_pinned_identity_and_signature(self):
        z,feed=self.bundle()
        raw=encode(feed)
        with z,patch.object(m,"KEY",self.public):
            with self.assertRaisesRegex(ValueError,"catalog/feed"):
                m.feed_record(self.row,raw,self.sign(raw))
            testrow=dict(self.row,size=feed["size"])
            self.assertEqual(m.feed_record(testrow,raw,self.sign(raw)),feed)
            with self.assertRaisesRegex(ValueError,"untrusted signature"):
                m.feed_record(testrow,raw,self.sign(raw+b" "))
            signed,_=m.inventory(z,testrow,feed)
            self.assertEqual(set(m.layout(signed)),{"test.mp3"})
            m.copy_verified(z,signed["files"][0])
            with self.assertRaisesRegex(ValueError,"SHA-256"):
                m.copy_verified(z,dict(signed["files"][0],sha256="0"*64))
            # Even a correctly test-signed container of zeros cannot pass the audio gate.
            project=self.folder/"project"
            with self.assertRaisesRegex(ValueError,"Layer III"):
                m.stage(z,m.layout(signed),self.folder,project)
            self.assertFalse(project.exists())
            self.assertFalse((self.folder/"store").exists())

    def test_reject_ambiguous_members_and_signature(self):
        with patch.object(m,"KEY",self.public):
            for extra in ("../escape","gamedata/music/test.mp3","bin/unknown.dll","/absolute"):
                with self.subTest(extra=extra):
                    z,feed=self.bundle(extra=extra)
                    with z,self.assertRaises(ValueError):m.inventory(z,self.row,feed)
            z,feed=self.bundle(damage=True)
            with z,self.assertRaisesRegex(ValueError,"untrusted signature"):m.inventory(z,self.row,feed)

    def test_unsupported(self):
        for path in ("gamedata/Music/foo.smp","gamedata/Music/v1/foo.mp3",
                     "gamedata/Music/LPT2.mp3","gamedata/Music/t.MP3.exe","foo.mp3"):
            with self.assertRaises(ValueError):m.layout(dict(self.manifest,files=[dict(path=path,size=1)]))
        with self.assertRaises(ValueError):m.layout(dict(self.manifest,conditions=[]))
        with self.assertRaises(ValueError):m.parse(b'{"id":"a","id":"b"}')
        with self.assertRaises(ValueError):m.local(Path("../other"))
        with self.assertRaises(ValueError):m.local(Path("//server/share/file"))
        with self.assertRaises(ValueError):
            m.layout(dict(self.manifest,files=self.manifest["files"]+[dict(path="gamedata/PALMusic/Test.mp3",size=22)]))

    def test_follow_requires_one_real_title(self):
        for owner,targets in m.FOLLOW.items():
            for name in targets:
                target="dbqw."+name
                req,conflicts=m.policy(owner,target,self.index,[])
                self.assertEqual(req["packages"],{target:self.index[target]["version"]})
                self.assertIn(m.MERGED,conflicts)
            for bad in (None,"dbqw.youai_v101","nonexistent"):
                with self.assertRaises(ValueError):m.policy(owner,bad,self.index,[])
        self.assertEqual(set(m.policy(m.MERGED,None,self.index,[])[1]),set(m.FOLLOW))
        with self.assertRaises(ValueError):m.policy(m.MERGED,"dbqw.ymlx_v27",self.index,[])

    def test_real_splitter_silent_data_only(self):
        source=self.folder/"zero.bin"
        source.write_bytes(bytes((8<<20)+17))
        dest=self.folder/"descriptor.json"
        store=self.folder/"store"
        m.split(source,dest,store)
        spec=m.parse(dest.read_bytes())
        self.assertEqual(len(spec["chunks"]),3)
        self.assertEqual(len(set(spec["chunks"])),2)
        self.assertEqual(b"".join((store/h).read_bytes() for h in spec["chunks"]),source.read_bytes())
        (store/spec["chunks"][0]).write_bytes(bytes(5))
        with self.assertRaises(ValueError):m.split(source,dest,store)


if __name__=="__main__":
    unittest.main()
