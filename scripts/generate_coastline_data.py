"""由固定上游GeoJSON生成离线海岸线数据；不下载或执行上游脚本。"""
import argparse
from hashlib import sha256,sha1
import json
import math
from pathlib import Path

def expected(root):
    folder=root/'public/vendor/natural-earth'
    metadata=json.loads((folder/'SOURCE.json').read_text(encoding='utf-8'))
    for name in ('ne_110m_coastline.geojson','LICENSE.md'):
        raw=(folder/name).read_bytes();record=metadata['files'][name]
        # Git检出可转换许可文本换行；海岸线原字节由.gitattributes固定。
        canonical=raw.replace(b'\r\n',b'\n') if name=='LICENSE.md' else raw
        if sha256(canonical).hexdigest()!=record['sha256'] or sha1(b'blob '+str(len(canonical)).encode()+b'\0'+canonical).hexdigest()!=record['gitBlob']:
            raise ValueError('上游来源字节或Git对象摘要不符：'+name)
    geo=json.loads((folder/'ne_110m_coastline.geojson').read_text(encoding='utf-8'))
    lines=[];vertices=0
    if geo['type']!='FeatureCollection':raise ValueError('海岸线须为GeoJSON要素集合')
    for feature in geo['features']:
        geometry=feature['geometry']
        if geometry['type']!='LineString':raise ValueError('海岸线只接受固定折线数据')
        points=geometry['coordinates']
        if len(points)<2:raise ValueError('海岸线折线过短')
        for point in points:
            if len(point)!=2 or any(type(v) not in (int,float) or not math.isfinite(v) for v in point) or not -180<=point[0]<=180 or not -90<=point[1]<=90:
                raise ValueError('海岸线经纬度无效')
        lines.append(points);vertices+=len(points)
    if len(lines)!=metadata['features'] or vertices!=metadata['vertices']:raise ValueError('海岸线要素或顶点数量不符')
    data=dict(schemaVersion=1,datasetId=metadata['datasetId'],version=metadata['version'],upstreamCommit=metadata['upstreamCommit'],
              sourceSha256=metadata['files']['ne_110m_coastline.geojson']['sha256'],sourceUrl=metadata['repository']+'/blob/'+metadata['upstreamCommit']+'/geojson/ne_110m_coastline.geojson',
              termsUrl=metadata['termsUrl'],lines=lines)
    script='/* Natural Earth公共领域海岸线；由固定GeoJSON生成，位置为概略背景。 */\n(function(root,factory){const value=factory();if(typeof module===\'object\'&&module.exports)module.exports=value;else root.GangyiCoastline=value;})(typeof globalThis===\'object\'?globalThis:this,function(){\n  \'use strict\';\n  const data='+json.dumps(data,ensure_ascii=False,separators=(',',':'))+';\n  function freeze(value){if(value&&typeof value===\'object\'){Object.values(value).forEach(freeze);Object.freeze(value);}return value;}\n  return freeze(data);\n});\n'
    return script.encode('utf-8'),metadata

def main():
    parser=argparse.ArgumentParser(description='生成或核对固定来源的离线海岸线数据')
    parser.add_argument('--root',type=Path,default=Path(__file__).resolve().parents[1]);parser.add_argument('--check',action='store_true');args=parser.parse_args()
    root=args.root.resolve();script,metadata=expected(root);target=root/'public/geography-coastline-data.js';digest=sha256(script).hexdigest()
    if args.check:
        if metadata.get('generatedSha256')!=digest or not target.exists() or target.read_bytes()!=script:raise ValueError('海岸线生成文件与固定来源不符，请重新生成并核对来源')
    else:
        target.write_bytes(script);metadata['generatedFile']='public/geography-coastline-data.js';metadata['generatedSha256']=digest
        (root/'public/vendor/natural-earth/SOURCE.json').write_text(json.dumps(metadata,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(dict(checked=args.check,features=metadata['features'],vertices=metadata['vertices'],generatedSha256=digest),ensure_ascii=False))

if __name__=='__main__':main()
