"""通过 FTP 校验安装本地试玩版，支持主动数据连接。"""
import argparse
import ftplib
import hashlib
import json
import os
import time
import uuid
from pathlib import Path


class FTP(ftplib.FTP):
    def makepasv(self):
        for attempt in range(8):
            try:
                return super().makepasv()
            except ftplib.error_temp as error:
                if not str(error).startswith('451') or attempt == 7:
                    raise
                time.sleep(1)


def digest_remote(ftp, path):
    digest = hashlib.sha256()
    try:
        ftp.size(path)
        ftp.retrbinary('RETR ' + path, digest.update, blocksize=65536)
    except (ftplib.error_perm, ftplib.error_temp) as error:
        if str(error).startswith(('550', '450 failed to open file')):
            return None
        raise
    return digest.hexdigest()


def mkdirs(ftp, path):
    current = ''
    for part in path.strip('/').split('/'):
        current += '/' + part
        try:
            ftp.mkd(current)
        except ftplib.error_perm as error:
            if not str(error).startswith(('550', '521')):
                raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--manifest', type=Path, required=True)
    parser.add_argument('--nro', type=Path, required=True)
    parser.add_argument('--readme', type=Path, required=True)
    parser.add_argument('--record', type=Path, required=True)
    parser.add_argument('--host', default='192.168.1.4')
    parser.add_argument('--port', type=int, default=5000)
    parser.add_argument('--active', action='store_true', help='使用主动数据连接，避开服务器 PASV 451')
    args = parser.parse_args()
    user = os.environ.get('PAL4_SWITCH_FTP_USER', 'anonymous')
    password = os.environ.get('PAL4_SWITCH_FTP_PASSWORD', '')
    manifest = json.loads(args.manifest.read_text(encoding='utf-8'))
    files = [f for f in manifest['files'] if '/PAL4/' in f['destination']]
    files += [dict(source=str(args.readme), destination='/switch/pal4-test/README.txt'),
              dict(source=str(args.nro), destination='/switch/pal4-test/pal4_test.nro')]
    run_id = time.strftime('%Y%m%d%H%M%S') + '-' + uuid.uuid4().hex[:8]
    records = []
    for index, item in enumerate(files, 1):
        with FTP() as ftp:
            ftp.connect(args.host, args.port, timeout=45)
            ftp.login(user, password)
            ftp.set_pasv(not args.active)
            ftp.voidcmd('TYPE I')
            source = Path(item['source'])
            target = item['destination']
            local_hash = hashlib.file_digest(source.open('rb'), 'sha256').hexdigest()
            if item.get('sha256') and local_hash.lower() != item['sha256'].lower():
                raise RuntimeError('Local manifest mismatch: ' + str(source))
            mkdirs(ftp, target.rsplit('/', 1)[0])
            remote_hash = digest_remote(ftp, target)
            action = 'unchanged'
            if remote_hash != local_hash:
                if '/PAL4/gamedata/' in target:
                    raise RuntimeError('Original game resource missing or different: ' + target)
                temporary = target + '.upload-' + run_id
                with source.open('rb') as stream:
                    ftp.storbinary('STOR ' + temporary, stream, blocksize=65536)
                if digest_remote(ftp, temporary) != local_hash:
                    raise RuntimeError('Temporary verification failed: ' + target)
                backup = target + '.previous-' + run_id
                if remote_hash is not None:
                    ftp.rename(target, backup)
                try:
                    ftp.rename(temporary, target)
                    if digest_remote(ftp, target) != local_hash:
                        raise RuntimeError('Installed verification failed: ' + target)
                except Exception:
                    if remote_hash is not None:
                        try:
                            ftp.rename(target, target + '.failed-' + run_id)
                        except ftplib.error_perm:
                            pass
                        ftp.rename(backup, target)
                    raise
                action = 'uploaded'
            records.append(dict(destination=target, bytes=source.stat().st_size,
                                sha256=local_hash, action=action))
            args.record.write_text(json.dumps(dict(host=args.host, port=args.port, data_mode='active' if args.active else 'passive', complete=len(records) == len(files),
                files=records), ensure_ascii=False, indent=2), encoding='utf-8')
            print(f'{index}/{len(files)} {action} {target}', flush=True)


if __name__ == '__main__':
    main()
