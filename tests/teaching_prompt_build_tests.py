"""从真实CMake配置核对模块正文和摘要，并拒绝会静默遗漏规则的格式。"""
from contextlib import contextmanager
from hashlib import sha256
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
MODULE=ROOT/'cmake/TeachingPrompts.cmake'
TARGET='components/component-generator.md'
FIELDS=['版本','角色','输入','输出','教学目标','约束','错误处理','评估标准']

@contextmanager
def project():
    temporary_root=Path(tempfile.gettempdir()).resolve()
    directory=Path(tempfile.mkdtemp(prefix='gangyi-prompt-build-')).resolve()
    try:
        shutil.copytree(ROOT/'prompts',directory/'prompts')
        (directory/'CMakeLists.txt').write_text('cmake_minimum_required(VERSION 3.20)\nproject(prompt_build_check NONE)\n'+f'include("{MODULE.as_posix()}")\n',encoding='utf-8')
        yield directory
    finally:
        # 仅清理本测试刚创建的临时目录，删除前再次核对绝对路径及专用前缀。
        resolved=directory.resolve()
        if resolved.parent!=temporary_root or not resolved.name.startswith('gangyi-prompt-build-'):
            raise RuntimeError('拒绝清理临时目录之外的路径')
        shutil.rmtree(resolved)

def configure(directory):
    result=subprocess.run(['cmake','-S',str(directory),'-B',str(directory/'build')],capture_output=True,text=True,encoding='utf-8',errors='replace',timeout=30)
    header=directory/'build/generated/teaching_prompt_modules.hpp'
    return result.returncode,result.stdout+result.stderr,header.read_bytes() if header.exists() else None

def modules(header):
    # C++翻译阶段统一源文件CRLF；正文按实际文本语义比较，来源摘要仍核对原字节。
    text=header.decode('utf-8').replace('\r\n','\n')
    return {id:dict(version=version,digest=digest,body=body) for id,version,digest,body in re.findall(r'\{"([^"]+)", "([^"]+)", "([0-9a-f]{64})", u8R"GY_PROMPT\((.*?)\)GY_PROMPT"\},',text,re.S)}

class TeachingPromptBuildTests(unittest.TestCase):
    def test_every_source_body_version_and_raw_digest_reaches_cpp(self):
        with project() as directory:
            code,output,header=configure(directory);self.assertEqual(code,0,output)
            embedded=modules(header);paths=list((directory/'prompts').rglob('*.md'));self.assertEqual(len(embedded),len(paths))
            for path in paths:
                id=path.relative_to(directory/'prompts').with_suffix('').as_posix()
                source=path.read_text(encoding='utf-8');expected=source.split('\n约束：',1)[1].split('\n错误处理：',1)[0]
                self.assertEqual(embedded[id]['body'],expected,id)
                self.assertEqual(embedded[id]['version'],re.search(r'^版本：(.*)$',source,re.M)[1].strip(),id)
                self.assertEqual(embedded[id]['digest'],sha256(path.read_bytes()).hexdigest(),id)
            self.assertIn('mode:selection',embedded['components/component-generator']['body'])
            self.assertIn('工具能力目录',embedded['components/component-generator']['body'])
            self.assertIn('minimumDelaySeconds',embedded['teaching/mastery-evaluator']['body'])
            self.assertIn('too_early',embedded['teaching/mastery-evaluator']['body'])

    def test_inline_labels_semicolons_and_multiline_constraints_are_preserved(self):
        with project() as directory:
            path=directory/'prompts'/TARGET;source=path.read_text(encoding='utf-8')
            extra='正文示例中的约束：不是新字段；保留 n、分号 ; 和完整后续段落。\n下一段也必须嵌入。\n'
            path.write_text(source.replace('错误处理：',extra+'错误处理：'),encoding='utf-8')
            code,output,header=configure(directory);self.assertEqual(code,0,output)
            self.assertIn(extra.rstrip('\n'),modules(header)['components/component-generator']['body'])

    def test_malformed_metadata_fails_without_creating_header(self):
        source=(ROOT/'prompts'/TARGET).read_text(encoding='utf-8')
        cases={
            '文末新增规则':source+'\n新增规则：不得静默丢弃。\n',
            '标题后新增规则':source.replace('\n版本：','\n标题后额外的教学规则。\n版本：'),
            '角色后新增规则':source.replace('\n输入：','\n不应放在元数据之间的规则。\n输入：'),
            '错误处理后新增规则':source.replace('\n评估标准：','\n不能放在错误处理之后的补充规则。\n评估标准：'),
            '重复约束字段':source.replace('错误处理：','约束：重复的完整字段。\n错误处理：'),
            '字段次序颠倒':source.replace('输入：','临时：',1).replace('输出：','输入：',1).replace('临时：','输出：',1),
            '正文短语不能冒充缺失字段':re.sub(r'^角色：[^\n]*\n','',source,flags=re.M).replace('教学目标：','教学目标：此处提及角色：但不是元数据。'),
            '空白值':re.sub(r'^输入：[^\n]*','输入： \t ',source,flags=re.M),
            '字段缩进':source.replace('\n教学目标：','\n 教学目标：'),
            '版本部分匹配':re.sub(r'^版本：[^\n]*','版本：valid-r1/不允许的后缀',source,flags=re.M),
            '原始字符串截断':source.replace('错误处理：',')GY_PROMPT"\n错误处理：')}
        for field in FIELDS:cases['缺少'+field]=re.sub(r'^'+field+'：[^\n]*\n?','',source,flags=re.M)
        for name,invalid in cases.items():
            with self.subTest(name=name),project() as directory:
                (directory/'prompts'/TARGET).write_text(invalid,encoding='utf-8')
                code,output,header=configure(directory);self.assertNotEqual(code,0,output)
                self.assertIn('components/component-generator',output);self.assertIsNone(header)

    def test_failed_reconfigure_does_not_replace_prior_valid_header(self):
        with project() as directory:
            code,output,original=configure(directory);self.assertEqual(code,0,output)
            path=directory/'prompts'/TARGET
            path.write_text(path.read_text(encoding='utf-8')+'\n文末错误新增的规则。\n',encoding='utf-8')
            code,output,after=configure(directory);self.assertNotEqual(code,0,output);self.assertEqual(after,original)

    def test_lf_crlf_keep_same_body_but_track_different_source_bytes(self):
        source=(ROOT/'prompts'/TARGET).read_text(encoding='utf-8')
        results=[]
        for newline in ('\n','\r\n'):
            with project() as directory:
                path=directory/'prompts'/TARGET;raw=source.replace('\n',newline).encode('utf-8');path.write_bytes(raw)
                code,output,header=configure(directory);self.assertEqual(code,0,output)
                module=modules(header)['components/component-generator'];self.assertEqual(module['digest'],sha256(raw).hexdigest());results.append(module)
        self.assertEqual(results[0]['body'],results[1]['body']);self.assertNotEqual(results[0]['digest'],results[1]['digest'])

if __name__=='__main__':unittest.main()
