#!/usr/bin/env python3
# Copyright (C) 2026 WideMelon contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Decode Windows-produced MP4 files with an independent H.264/AAC decoder.

Some Media Foundation RGB decoders report the logical stride while returning
macroblock-padded rows for cropped H.264 sizes. Validate the actual files with
FFmpeg as well; FFmpeg is a test tool and is not needed by the distributed app.
"""
from pathlib import Path
import array,json,math,subprocess,sys

RATE=598261/10000
CASES=[('mp4_smoke.mp4',180,320,192,0),('mp4_wide.mp4',30,2736,1536,0),
       ('mp4_even.mp4',30,342,194,0),('capture_top.mp4',18,448,192,1),
       ('capture_bottom.mp4',18,256,192,2),('capture_both.mp4',18,448,384,3)]

def verify(path,frames,width,height,mode):
    metadata=json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams','-of','json',str(path)]))
    video=next(s for s in metadata['streams'] if s['codec_type']=='video')
    audio=next(s for s in metadata['streams'] if s['codec_type']=='audio')
    assert video['codec_name']=='h264' and video['profile']=='High'
    assert video['width']==width and video['height']==height
    assert int(video['has_b_frames'])==0
    assert audio['codec_name']=='aac' and int(audio['channels'])==2 and int(audio['sample_rate'])==48000
    assert abs(float(video['duration'])-frames/RATE)<.004
    assert abs(float(audio['duration'])-frames/RATE)<.05
    info=json.loads(subprocess.check_output(['ffprobe','-v','error','-select_streams','v:0',
        '-show_frames','-show_entries','frame=best_effort_timestamp_time','-of','json',str(path)]))
    assert len(info['frames'])==frames
    for n,f in enumerate(info['frames']):assert abs(float(f['best_effort_timestamp_time'])-n/RATE)<.003
    decode=subprocess.Popen(['ffmpeg','-v','error','-i',str(path),'-map','0:v:0','-f','rawvideo','-pix_fmt','rgb24','-'],stdout=subprocess.PIPE)
    count=0
    try:
        while True:
            data=decode.stdout.read(width*height*3)
            if not data:break
            assert len(data)==width*height*3
            def pixel(x,y):return data[(y*width+x)*3:(y*width+x)*3+3]
            if mode==0:
                identity=sum((sum(pixel(16+bit*28,12))//3>127)<<bit for bit in range(8))
                assert identity==count%256,(path.name,count,identity)
            for y,red in [(height//4,mode!=2),(height*3//4,mode==1)]:
                p=pixel(width//2,y);assert p[0 if red else 2]>200 and p[2 if red else 0]<50
            if mode==2:
                p=pixel(2,height//2);assert p[2]>200 and p[0]<50 # centered bottom crop, no yellow margins
            if mode==3:assert max(pixel(2,height*3//4))<25 # bottom screen is centered
            count+=1
    finally:
        decode.stdout.close()
        result=decode.wait()
    assert result==0 and count==frames
    raw=subprocess.check_output(['ffmpeg','-v','error','-i',str(path),'-map','0:a:0','-f','s16le','-acodec','pcm_s16le','-'])
    samples=array.array('h');samples.frombytes(raw)
    if sys.byteorder!='little':samples.byteswap()
    assert abs(len(samples)//2-frames/RATE*48000)<=2048
    begin=4096;end=min(len(samples)//2,round(frames/RATE*48000)-2048)
    assert end>begin
    for c in range(2):
        channel=samples[begin*2+c:end*2+c:2]
        rms=math.sqrt(sum(v*v for v in channel)/len(channel));assert rms>3000
        crossings=sum(a<0<=b for a,b in zip(channel,channel[1:]))
        frequency=crossings*48000/len(channel)
        assert abs(frequency-(880 if mode==0 and c==1 else 440))<12,(path.name,c,frequency)
    print(f'{path.name}: {frames} ordered frames, {width}x{height}, stereo AAC and emulation timestamps correct')

if __name__=='__main__':
    root=Path(sys.argv[1])
    for name,frames,width,height,mode in CASES:
        path=next(root.rglob(name))
        verify(path,frames,width,height,mode)
