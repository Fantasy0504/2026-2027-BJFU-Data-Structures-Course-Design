const repositoryPrefix = '../../../'

const sourceAssets = import.meta.glob<string>([
  '../../../stages/*/*.cpp',
  '../../../stages/21_stock_qa/{CMakeLists.txt,src/*.{cpp,h}}',
  '../../../huawei-ascend/level{15,16}/source/{CMakeLists.txt,ascend/*.asc,include/*.hpp,scripts/*.sh,src/*.cpp}',
], { eager: true, import: 'default', query: '?url&no-inline' })

export interface CourseFile {
  path: string
  repositoryPath: string
  url: string
}

const stages = [
  { stage: 1, title: '股票基本信息的存储', root: 'stages/01_storage' },
  { stage: 2, title: '股票基本信息的删除', root: 'stages/02_delete' },
  { stage: 3, title: '股票基本信息的修改', root: 'stages/03_modify' },
  { stage: 4, title: '顺序查找', root: 'stages/04_sequential_search' },
  { stage: 5, title: '折半查找', root: 'stages/05_binary_search' },
  { stage: 6, title: '二叉排序树查找', root: 'stages/06_bst_search' },
  { stage: 7, title: 'B 树查找', root: 'stages/07_btree_search' },
  { stage: 8, title: '字典树前缀查找', root: 'stages/08_trie_search' },
  { stage: 9, title: '开放地址法散列查找', root: 'stages/09_open_addressing' },
  { stage: 10, title: '链地址法散列查找', root: 'stages/10_chaining' },
  { stage: 11, title: '直接插入排序', root: 'stages/11_insertion_sort' },
  { stage: 12, title: '快速排序', root: 'stages/12_quick_sort' },
  { stage: 13, title: '堆排序', root: 'stages/13_heap_sort' },
  { stage: 14, title: '归并排序', root: 'stages/14_merge_sort' },
  { stage: 15, title: '顺序表并行评估', root: 'huawei-ascend/level15/source', entry: 'src/cpu_main.cpp' },
  { stage: 16, title: '二叉树并行评估', root: 'huawei-ascend/level16/source', entry: 'src/cpu_main.cpp' },
  { stage: 17, title: '实体识别', root: 'stages/15_entity_recognition' },
  { stage: 18, title: '关系抽取', root: 'stages/16_relation_extraction' },
  { stage: 19, title: '图谱查询', root: 'stages/17_knowledge_graph' },
  { stage: 20, title: '股票推荐', root: 'stages/18_stock_recommendation' },
  { stage: 21, title: 'AI 智能问答', root: 'stages/21_stock_qa', entry: 'src/main.cpp' },
]

export const courseSources = stages.map(({ stage, title, root, entry }) => {
  const prefix = `${repositoryPrefix}${root}/`
  const files = Object.entries(sourceAssets)
    .filter(([asset]) => asset.startsWith(prefix))
    .map(([asset, url]) => ({ path: asset.slice(prefix.length), repositoryPath: asset.slice(repositoryPrefix.length), url }))
    .sort((a, b) => a.path.localeCompare(b.path))
  return { stage, title, files, entry: files.find((file) => file.path === entry) ?? files[0] }
})
