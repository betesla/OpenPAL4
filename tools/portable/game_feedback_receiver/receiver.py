"""Loopback-only OpenPAL4 game feedback receiver; expose through a rate-limited proxy."""
import argparse
from contextlib import closing
import base64
import binascii
import hashlib
import html
import os
import json
import math
import re
import socket
import sqlite3
import struct
import sys
import threading
import time
import uuid
import zlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROUTE = '/v1/game-feedback'
BODY_LIMIT = 8 * 1024 * 1024
PNG_LIMIT = 5 * 1024 * 1024
PIXEL_LIMIT = 16_777_216
RAW_LIMIT = 128 * 1024 * 1024
MAX_REPORTS = 20000
MAX_BYTES = 2 * 1024 * 1024 * 1024


def unique(pairs):
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError('duplicate key')
    return result


def bad_constant(_):
    raise ValueError('non-finite number')


def identifier(value):
    if not isinstance(value, str):
        raise ValueError('invalid id')
    parsed = uuid.UUID(value)
    if str(parsed) != value or parsed.version != 4 or parsed.variant != uuid.RFC_4122:
        raise ValueError('invalid id')
    return value


def bounded_text(value, limit):
    if not isinstance(value, str) or len(value) > limit or any(ord(c) < 32 and c not in '\n\r\t' for c in value):
        raise ValueError('invalid text')
    value.encode('utf-8')
    return value


def bounded_context(value, depth=0):
    if depth > 6:
        raise ValueError('context too deep')
    if value is None or type(value) is bool:
        return
    if type(value) is str:
        bounded_text(value, 1024)
    elif type(value) is int:
        if not -(2**63) <= value < 2**63: raise ValueError('number out of bounds')
    elif type(value) is float:
        if not math.isfinite(value) or abs(value) > 1e30: raise ValueError('number out of bounds')
    elif type(value) is list:
        if len(value) > 64: raise ValueError('context too large')
        for item in value: bounded_context(item, depth+1)
    elif type(value) is dict:
        if len(value) > 64: raise ValueError('context too large')
        for key, item in value.items():
            bounded_text(key, 128)
            bounded_context(item, depth+1)
    else:
        raise ValueError('invalid context')


def validate_png(data):
    if len(data) > PNG_LIMIT or not data.startswith(b'\x89PNG\r\n\x1a\n'):
        raise ValueError('invalid PNG')
    pos = 8
    ihdr = None
    pieces = []
    state = 0
    chunks = 0
    palette = False
    while pos + 12 <= len(data):
        chunks += 1
        if chunks > 4096: raise ValueError('too many PNG chunks')
        size = struct.unpack_from('>I', data, pos)[0]
        end = pos + 12 + size
        if end > len(data): raise ValueError('truncated PNG')
        kind = data[pos+4:pos+8]
        chunk = data[pos+8:pos+8+size]
        if not all(65 <= x <= 90 or 97 <= x <= 122 for x in kind): raise ValueError('invalid PNG chunk')
        crc = struct.unpack_from('>I', data, pos+8+size)[0]
        if zlib.crc32(chunk, zlib.crc32(kind)) != crc: raise ValueError('PNG CRC mismatch')
        if kind == b'IHDR':
            if ihdr is not None or pos != 8 or size != 13: raise ValueError('invalid IHDR')
            ihdr = struct.unpack('>IIBBBBB', chunk)
            width,height,depth,color,compression,filtering,interlace = ihdr
            valid = {0:{1,2,4,8,16}, 2:{8,16}, 3:{1,2,4,8}, 4:{8,16}, 6:{8,16}}
            if not width or not height or width > 8192 or height > 8192 or width*height > PIXEL_LIMIT or depth not in valid.get(color,set()) or compression or filtering or interlace not in (0,1):
                raise ValueError('unsupported PNG geometry')
        elif ihdr is None: raise ValueError('missing IHDR')
        elif kind == b'PLTE':
            if state or palette or not size or size % 3 or size > 768 or ihdr[3] in (0,4): raise ValueError('invalid palette')
            palette = True
        elif kind == b'IDAT':
            if state == 2 or ihdr[3] == 3 and not palette: raise ValueError('invalid IDAT order')
            state = 1
            pieces.append(chunk)
        elif kind == b'IEND':
            if size or state == 0 or end != len(data): raise ValueError('invalid IEND')
            break
        else:
            if state == 1: state = 2
            if kind[0] & 32 == 0: raise ValueError('unknown critical chunk')
        pos = end
    else: raise ValueError('missing IEND')
    width,height,depth,color,_,_,interlace = ihdr
    channels = {0:1,2:3,3:1,4:2,6:4}[color]
    passes = [(0,0,1,1)] if not interlace else [(0,0,8,8),(4,0,8,8),(0,4,4,8),(2,0,4,4),(0,2,2,4),(1,0,2,2),(0,1,1,2)]
    rows=[]
    for x,y,dx,dy in passes:
        w=max(0,(width-x+dx-1)//dx); h=max(0,(height-y+dy-1)//dy)
        if w and h: rows.extend([1+(w*channels*depth+7)//8]*h)
    expected=sum(rows)
    if expected > RAW_LIMIT: raise ValueError('PNG too large decoded')
    decoder=zlib.decompressobj()
    raw=decoder.decompress(b''.join(pieces), expected+1)
    if len(raw) != expected or not decoder.eof or decoder.unused_data or decoder.unconsumed_tail:
        raise ValueError('invalid PNG compressed pixels')
    offset=0
    for row in rows:
        if raw[offset] > 4: raise ValueError('invalid PNG filter')
        offset += row
    return width,height


def parse_report(raw):
    report=json.loads(raw.decode('utf-8'), object_pairs_hook=unique, parse_constant=bad_constant)
    fields={'schemaVersion','reportId','testerId','nickname','comment','markers','screenshotPngBase64','context'}
    if type(report) is not dict or set(report) != fields or type(report['schemaVersion']) is not int or report['schemaVersion'] != 1:
        raise ValueError('invalid report fields')
    identifier(report['reportId']); identifier(report['testerId'])
    bounded_text(report['nickname'],64); bounded_text(report['comment'],4000)
    markers=report['markers']
    if type(markers) is not list or len(markers)>32: raise ValueError('invalid markers')
    for marker in markers:
        if type(marker) is not dict or not {'x','y'} <= marker.keys() <= {'x','y','label'}: raise ValueError('invalid marker')
        for axis in ('x','y'):
            n=marker[axis]
            if type(n) not in (int,float) or not math.isfinite(n) or not 0 <= n <= 1: raise ValueError('invalid marker coordinate')
        if marker.get('label') is not None: bounded_text(marker['label'],256)
    if type(report['context']) is not dict: raise ValueError('invalid context')
    bounded_context(report['context'])
    encoded=report.pop('screenshotPngBase64')
    if type(encoded) is not str or len(encoded) > ((PNG_LIMIT+2)//3)*4: raise ValueError('invalid image')
    image=base64.b64decode(encoded, validate=True)
    validate_png(image)
    metadata=json.dumps(report,ensure_ascii=False,sort_keys=True,separators=(',',':'),allow_nan=False).encode('utf-8')
    digest=hashlib.sha256(metadata+b'\0'+image).digest()
    return report,metadata,image,digest


class Store:
    def __init__(self, directory):
        self.directory=directory
        if not directory.is_dir(): raise RuntimeError('state directory must already exist')
        self.path=directory/'feedback.sqlite3'
        with closing(self.connect()) as db, db:
            db.execute('CREATE TABLE IF NOT EXISTS reports (id TEXT PRIMARY KEY, tester TEXT NOT NULL, nickname TEXT NOT NULL, created INTEGER NOT NULL, metadata BLOB NOT NULL, png BLOB NOT NULL, digest BLOB NOT NULL)')
            db.execute('CREATE INDEX IF NOT EXISTS reports_tester ON reports(tester)')
    def connect(self):
        return sqlite3.connect(self.path, timeout=10)
    def save(self, report, metadata, image, digest):
        with closing(self.connect()) as db, db:
            db.execute('BEGIN IMMEDIATE')
            old=db.execute('SELECT digest FROM reports WHERE id=?',(report['reportId'],)).fetchone()
            if old: return 200 if old[0]==digest else 409
            count,total=db.execute('SELECT count(*),coalesce(sum(length(metadata)+length(png)),0) FROM reports').fetchone()
            if count>=MAX_REPORTS or total+len(metadata)+len(image)>MAX_BYTES: return 507
            db.execute('INSERT INTO reports VALUES (?,?,?,?,?,?,?)',(report['reportId'],report['testerId'],report['nickname'],int(time.time()),metadata,image,digest))
            return 201


class Server(ThreadingHTTPServer):
    daemon_threads=True
    request_queue_size=16
    def __init__(self, port, store):
        self.store=store;self.slots=threading.BoundedSemaphore(4)
        super().__init__(('127.0.0.1',port),Handler)
    def process_request(self,request,address):
        if not self.slots.acquire(False): self.shutdown_request(request); return
        try: super().process_request(request,address)
        except BaseException: self.slots.release(); raise
    def process_request_thread(self,request,address):
        try: super().process_request_thread(request,address)
        finally: self.slots.release()
    def handle_error(self,request,address): print('feedback receiver request failed',flush=True)


class Handler(BaseHTTPRequestHandler):
    timeout=10
    def log_message(self,*args): pass
    def respond(self,code,value):
        body=json.dumps(value,separators=(',',':')).encode('ascii')
        self.send_response(code);self.send_header('Content-Type','application/json');self.send_header('Cache-Control','no-store');self.send_header('Content-Length',str(len(body)));self.end_headers();self.wfile.write(body)
    def do_GET(self): self.respond(405,{'error':'POST required'})
    def do_POST(self):
        if self.path != ROUTE: return self.respond(404,{'error':'not found'})
        if self.headers.get_content_type()!='application/json' or self.headers.get('Content-Encoding') or self.headers.get('Transfer-Encoding'):
            return self.respond(415,{'error':'unencoded JSON required'})
        lengths=self.headers.get_all('Content-Length',[])
        if len(lengths)!=1 or not re.fullmatch(r'[0-9]{1,12}',lengths[0]): return self.respond(411,{'error':'content length required'})
        remaining=int(lengths[0])
        if remaining>BODY_LIMIT: return self.respond(413,{'error':'report too large'})
        data=bytearray();deadline=time.monotonic()+self.timeout
        try:
            while remaining:
                left=deadline-time.monotonic()
                if left<=0: raise socket.timeout()
                self.connection.settimeout(left)
                block=self.rfile.read1(min(remaining,65536))
                if not block: raise ValueError('truncated body')
                data.extend(block);remaining-=len(block)
            report,metadata,image,digest=parse_report(data)
        except socket.timeout: return self.respond(408,{'error':'body read timed out'})
        except (ValueError,TypeError,UnicodeError,binascii.Error,RecursionError,zlib.error,OverflowError): return self.respond(400,{'error':'invalid report'})
        try: code=self.server.store.save(report,metadata,image,digest)
        except (OSError,sqlite3.Error):
            print('feedback receiver storage failure',flush=True);return self.respond(503,{'error':'storage unavailable'})
        if code in (200,201): return self.respond(code,{'reportId':report['reportId']})
        return self.respond(code,{'error':'report ID conflict' if code==409 else 'storage capacity reached'})


def export_report(store, report_id, output):
    """Export one record to a new private directory; never overwrite a path."""
    identifier(report_id)
    with closing(store.connect()) as db:
        row = db.execute('SELECT metadata,png FROM reports WHERE id=?', (report_id,)).fetchone()
    if row is None:
        raise ValueError('report not found')
    metadata, image = row
    report = json.loads(metadata.decode('utf-8'), object_pairs_hook=unique, parse_constant=bad_constant)
    if report.get('reportId') != report_id:
        raise ValueError('stored report ID mismatch')
    width, height = validate_png(image)
    radius = max(width, height) * .012
    marks = []
    for index, marker in enumerate(report['markers'], 1):
        x, y = float(marker['x']) * width, float(marker['y']) * height
        label = html.escape(str(marker.get('label') or ''), quote=True)
        marks.append(f'<g><title>{index}. {label}</title><circle cx="{x:.6f}" cy="{y:.6f}" r="{radius:.6f}"/><text x="{x:.6f}" y="{y:.6f}">{index}</text></g>')
    escaped = html.escape(json.dumps(report, ensure_ascii=False, indent=2), quote=True)
    encoded = base64.b64encode(image).decode('ascii')
    page = f'''<!doctype html><html lang="zh"><head><meta charset="utf-8">
<meta http-equiv="Content-Security-Policy" content="default-src 'none'; img-src data:; style-src 'unsafe-inline'">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>PAL4 feedback {report_id}</title>
<style>body{{font:16px sans-serif;max-width:1200px;margin:2rem auto;padding:0 1rem;background:#151b25;color:#eee}}
.picture{{position:relative;width:100%}}img{{display:block;width:100%;height:auto}}svg{{position:absolute;inset:0;width:100%;height:100%}}
circle{{fill:#d82020;stroke:white;stroke-width:{radius*.17:.4f}}}text{{fill:white;text-anchor:middle;dominant-baseline:central;font-size:{radius*1.15:.4f}px;font-weight:bold}}pre{{white-space:pre-wrap;overflow-wrap:anywhere}}</style></head>
<body><h1>反馈 {report_id}</h1><div class="picture"><img alt="原始截图" src="data:image/png;base64,{encoded}">
<svg viewBox="0 0 {width} {height}" xmlns="http://www.w3.org/2000/svg">{''.join(marks)}</svg></div>
<h2>报告数据</h2><pre>{escaped}</pre></body></html>'''.encode('utf-8')
    # mkdir is exclusive; a symlink, existing file or directory is rejected.
    # The parent is administrator-selected and must already exist.
    output.mkdir(mode=0o700)
    for name, contents in (('screenshot.png', image), ('report.json', metadata), ('index.html', page)):
        fd = os.open(output / name, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(fd, 'wb') as stream:
            stream.write(contents)



def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--directory',required=True,type=Path)
    sub=parser.add_subparsers(dest='command',required=True)
    serve=sub.add_parser('serve');serve.add_argument('--port',type=int,default=41828)
    stats=sub.add_parser('stats')
    stats.add_argument('--exclude-tester', action='append', default=[],
                       help='omit this tester UUID from the displayed totals, without deleting reports')
    export=sub.add_parser('export');export.add_argument('reportId');export.add_argument('--output',required=True,type=Path)
    args=parser.parse_args()
    store=Store(args.directory)
    if args.command=='serve':
        with Server(args.port,store) as server: server.serve_forever()
    elif args.command=='export':
        try: export_report(store,args.reportId,args.output)
        except (ValueError, OSError, sqlite3.Error) as error: parser.exit(1, f'export failed: {error}\n')
    else:
        try:
            excluded = {identifier(value) for value in args.exclude_tester}
        except ValueError as error:
            parser.exit(1, f'stats failed: {error}\n')
        sys.stdout.reconfigure(encoding='utf-8')
        with closing(store.connect()) as db:
            rows=db.execute('SELECT tester,count(*),max(created) FROM reports GROUP BY tester ORDER BY count(*) DESC,tester').fetchall()
            testers = [
                {'testerId': tester, 'count': count, 'lastReportUnix': last,
                 'nickname': db.execute('SELECT nickname FROM reports WHERE tester=? ORDER BY created DESC,rowid DESC LIMIT 1',
                                        (tester,)).fetchone()[0]}
                for tester, count, last in rows if tester not in excluded
            ]
            print(json.dumps({'reports': sum(t['count'] for t in testers), 'testers': len(testers),
                              'perTester': testers}, ensure_ascii=False, indent=2))
if __name__=='__main__': main()
