/* 同一探索协议在浏览器与后端之外的纯数据边界回归。 */
const test = require('node:test');
const assert = require('node:assert/strict');
const engine = require('../public/interactive-learning.js');
const schema = require('../schemas/interactive-labs-v1.schema.json');
const config = {type: 'sets', schemaVersion: 1, universe: ['1', '2', '3'], setA: ['1', '2'], setB: ['2', '3']};
const state = {schemaVersion: 1, contentVersion: 4, setA: ['1', '2'], setB: ['1', '2', '3']};

test('交集符合同时属于两集合的定义，含空集和全集', () => {
  const universe = ['a', 'b', 'c', 'd'];
  for (let a = 0; a < 16; a++) for (let b = 0; b < 16; b++) {
    const setA = universe.filter((_, i) => a & (1 << i));
    const setB = universe.filter((_, i) => b & (1 << i));
    const result = engine.intersection({universe}, {setA, setB});
    assert.deepEqual(result, universe.filter((_, i) => (a & b) & (1 << i)));
  }
});

test('拒绝未知组件与无效配置，不执行任意代码', () => {
  // 生成的互动程序使用单独的校验器，其余组件声明在通用图示 Schema 中。
  const declared = ['sets', 'generated_lab', ...schema.oneOf.map(entry=>entry.properties.type.const)];
  assert.equal(new Set(engine.types).size, engine.types.length, '注册类型不能重复');
  assert.deepEqual([...engine.types].sort(), declared.sort(), '注册类型须包含全部公开组件');
  for (const patch of [{type: 'javascript'}, {schemaVersion: true}, {universe: []}, {setA: ['9']}, {setA: ['1', '1']}, {setA: [1]}, {universe: ['中'.repeat(22)]}])
    assert.throws(() => engine.validate({...config, ...patch}));
});

test('拒绝陈旧状态和自报成绩，状态独立于调用者可变数组', () => {
  assert.throws(() => engine.checkedState(config, state, 5));
  assert.throws(() => engine.checkedState(config, {...state, score: 100}, 4));
  assert.throws(() => engine.checkedState(config, {...state, intersection: ['fake']}, 4));
  const checked = engine.checkedState(config, state, 4);
  checked.setA.push('3');
  assert.deepEqual(state.setA, ['1', '2']);
});

test('恶意标记只是文字数据，缺少渲染器不得静默执行', () => {
  const text = '<img src=x onerror=alert(1)>';
  assert.equal(engine.validate({...config, universe: [text], setA: [text], setB: []}).universe[0], text);
  assert.throws(() => engine.mount(null, {type: 'unregistered'}));
});

test('并交容斥、补集与子集关系在所有小集合组合上成立', () => {
  const universe = ['1', '2', '3', '4'];
  for (let a = 0; a < 16; a++) for (let b = 0; b < 16; b++) {
    const setA = universe.filter((_, index) => a & (1 << index));
    const setB = universe.filter((_, index) => b & (1 << index));
    const result = engine.calculateSets({universe}, {setA, setB});
    assert.equal(result.union.length + result.intersection.length, setA.length + setB.length);
    assert.equal(result.complementA.length + setA.length, universe.length);
    assert.equal(result.complementB.length + setB.length, universe.length);
    assert.equal(result.relations.equal, a === b);
    assert.equal(result.relations.aSubsetB, (a & b) === a);
    assert.equal(result.relations.aProperSubsetB, (a & b) === a && a !== b);
  }
  assert.equal(engine.validate(config).operation, 'intersection');
  for (const operation of engine.setOperations) assert.equal(engine.validate({...config, operation}).operation, operation);
  assert.throws(() => engine.validate({...config, operation: 'generated_script'}));
});
