"""默认只读采样指定对白的FPS；仅显式--advance允许发送游戏输入。"""
import argparse
import json
from pathlib import Path
import socket
import statistics
import time


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--advance',action='store_true',help='仅在用户明确授权推进时使用；会新游戏、跳视频和确认对白')
    parser.add_argument('--address',required=True)
    parser.add_argument('--version',required=True)
    parser.add_argument('--dialog',type=int,default=13)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    def command(text):
        if text!='STATUS' and not args.advance:raise RuntimeError('只读模式禁止发送游戏输入')
        # 独立临时端口隔离迟到的UDP应答，避免把上一次输入确认当作状态。
        for attempt in range(3 if text=='STATUS' else 1):
            try:
                with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as channel:
                    channel.settimeout(3);channel.sendto(text.encode('ascii'),(args.address,36778));return json.loads(channel.recv(65000))
            except (OSError,ValueError):
                if text!='STATUS' or attempt==2:raise

    last_action=None;deadline=time.monotonic()+240;arrived=None
    while time.monotonic()<deadline:
        try:state=command('STATUS')
        except (OSError,ValueError):time.sleep(.5);continue
        if state.get('version')!=args.version:raise RuntimeError('设备不是待测版本')
        if not state.get('started'):
            if not args.advance:raise RuntimeError('只读模式：请手动启动游戏并抵达目标对白')
            if last_action!='new_game':command('NEW_GAME');last_action='new_game'
            time.sleep(.5);continue
        if state.get('game_state')=='failed':raise RuntimeError('测试途中失败：服务'+str(state.get('last_service')))
        dialog=state.get('dialog',{})
        if dialog.get('id',0)>args.dialog:raise RuntimeError('已经越过目标对白，不能冒充同点比较')
        if dialog.get('id')==args.dialog and dialog.get('visible') and dialog.get('configured'):
            arrived=state;break
        if not args.advance:raise RuntimeError('只读模式：当前未在目标对白，请手动推进')
        if state.get('last_service')==297:
            action=('skip',state['game_calls'],state.get('movies_skipped'))
            if action!=last_action:command('SKIP_MOVIE');last_action=action
        elif dialog.get('visible') and dialog.get('configured'):
            action=('confirm',dialog['id'],dialog['page'],dialog['shown']==dialog['page_end'])
            if action!=last_action:command('CONFIRM');last_action=action;print('确认对白',dialog['id'],flush=True)
        time.sleep(.5)
    if arrived is None:raise RuntimeError('未到目标对白')
    time.sleep(2);samples=[]
    for i in range(8):
        state=command('STATUS');dialog=state.get('dialog',{})
        if dialog.get('id')!=args.dialog or not dialog.get('visible') or state.get('gl_error')!=0:raise RuntimeError('采样期间场景改变或GL错误')
        samples.append(dict(version=state['version'],fps=state['fps'],calls=state['game_calls'],dialog_id=dialog['id'],gl_error=state['gl_error']))
        time.sleep(.5)
    report=dict(passed=True,samples=samples,mean_fps=statistics.mean(x['fps'] for x in samples),minimum_fps=min(x['fps'] for x in samples),maximum_fps=max(x['fps'] for x in samples),dialog_id=args.dialog,version=args.version)
    args.output.write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8');print(json.dumps(report),flush=True)


if __name__=='__main__':main()
