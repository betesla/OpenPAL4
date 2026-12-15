"""Switch 测试程序 FTP 更新：临时上传、读回校验、保留上一版。"""
import argparse
import ftplib
import hashlib
import io
import json
import os
import time
from pathlib import Path


class RetryFTP(ftplib.FTP):
    def makepasv(self):
        # sys-ftpd完成连续数据连接后可能短暂返回451；仅重试无副作用的PASV。
        for attempt in range(5):
            try:
                return super().makepasv()
            except ftplib.error_temp as error:
                if not str(error).startswith('451') or attempt == 4:
                    raise
                time.sleep(1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--host', required=True)
    parser.add_argument('--port', type=int, default=5000)
    parser.add_argument('--user', required=True)
    parser.add_argument('--stage', type=Path, required=True)
    parser.add_argument('--record', type=Path, required=True)
    args = parser.parse_args()
    password = os.environ.get('PAL4_SWITCH_FTP_PASSWORD')
    if password is None:
        parser.error('请通过 PAL4_SWITCH_FTP_PASSWORD 提供密码；不要写入源码或部署记录')
    records = []
    for name in ('pal4_test.nro', 'README.txt'):
        with RetryFTP() as ftp:
            ftp.connect(args.host, args.port, timeout=20)
            ftp.login(args.user, password)
            ftp.cwd('/switch/pal4-test')
            data = (args.stage / name).read_bytes()
            temporary = name + '.upload'
            ftp.storbinary('STOR ' + temporary, io.BytesIO(data), blocksize=65536)
            digest = hashlib.sha256(data).hexdigest().upper()
            if ftp.size(temporary) != len(data):
                raise RuntimeError('FTP临时文件尺寸不符：' + name)
            def exists(member):
                try:
                    return ftp.size(member) is not None
                except ftplib.error_perm as error:
                    if str(error).startswith('550'):
                        return False
                    raise
            backup = name + '.previous'
            if exists(backup):
                ftp.delete(backup)
            had_previous = exists(name)
            if had_previous:
                ftp.rename(name, backup)
            try:
                ftp.rename(temporary, name)
                installed = io.BytesIO()
                ftp.retrbinary('RETR ' + name, installed.write, blocksize=65536)
                if installed.getvalue() != data:
                    raise RuntimeError('FTP最终文件读回不符：' + name)
            except Exception:
                if had_previous:
                    if exists(name):
                        ftp.delete(name)
                    ftp.rename(backup, name)
                raise
            records.append(dict(member=name, bytes=len(data), sha256=digest))
            # 每个文件成功即保存；后续FTP临时故障不能抹掉已核验的更新证据。
            args.record.write_text(json.dumps(dict(host=args.host, port=args.port,
                destination='/switch/pal4-test', files=records, complete=len(records) == 2),
                ensure_ascii=False, indent=2), encoding='utf-8')
            print('FTP上传并读回核验通过：', name, digest, flush=True)


if __name__ == '__main__':
    main()
