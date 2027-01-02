# Swap 函数分层分析

**日期**: 2027-01-02  
**状态**: 需要进一步讨论

---

## 背景

用户指出 `vmm_radix_tree_evict_user_leaf` 和 `vmm_radix_tree_scan_user_range` 这两个函数应该放在 `mm_user_utils` 层，而不是 `vmm_radix_tree` 层，因为它们是多层编排操作。

根据 `mm_user_utils.h` 的文档：
- **mm_user_utils 应该包含**：触及多个层（radix + map/unmap + PMM + rmap）的函数
- **mm_user_utils 不应该包含**：只转发到单一层的包装器

---

## 分析

### 1. `vmm_radix_tree_evict_user_leaf` 的性质

**操作内容**：
1. 调用 `have_mapped`（页表层）查询页面
2. 调用 `unmap`（页表层）解除映射，存储 swap_info
3. 操作 rmap（分离）
4. 操作 radix tree（设置 LAZY，清除 VALID）

**问题**：
- 这确实是多层操作（radix + 页表 + rmap + PMM zone lock）
- **但是**，实现中直接访问了 radix tree 的内部结构（leaf）
- mm_user_utils 的函数通常使用高层 API（如 `vmm_radix_tree_query_range`），不直接操作 leaf

**矛盾**：
- 从功能上看，应该放在 mm_user_utils
- 从实现上看，需要直接操作 radix tree 内部结构，这更适合 vmm_radix_tree 层

### 2. `vmm_radix_tree_scan_user_range` 的性质

**操作内容**：
1. 遍历 radix tree
2. 对每个 VALID leaf 调用 `have_mapped`（页表层）

**分析**：
- 这确实是多层操作（radix tree 遍历 + 页表查询）
- 应该放在 mm_user_utils
- 实现上可以使用 radix tree 的 walk 基础设施

---

## 可能的解决方案

### 方案 A：保持现状（在 vmm_radix_tree 层）

**理由**：
- evict 操作需要直接操作 radix tree 内部结构
- 这两个函数都是相对底层的操作
- 兼容层可以直接调用这些函数

**缺点**：
- 违反了 mm_user_utils 的设计原则
- 可能导致分层不清晰

### 方案 B：重构为使用高层 API

**思路**：
- 将 evict 操作分解为多个步骤
- 使用现有的高层 API（如 `vmm_radix_tree_leaf_unbind_range`）
- 在 mm_user_utils 层编排这些步骤

**问题**：
- 可能没有合适的现成 API
- 可能需要新增 radix tree API
- 实现复杂度增加

### 方案 C：混合方案

**思路**：
- `scan_range` 移到 mm_user_utils（可以使用 walk 基础设施）
- `evict_page` 保持在 vmm_radix_tree（需要直接操作 leaf）
- 或者为 evict 提供一个更高层的包装器在 mm_user_utils

**优点**：
- 更符合各层的设计原则
- scan_range 确实适合 mm_user_utils

### 方案 D：重新设计 evict 操作

**思路**：
- 重新思考 evict 操作的设计
- 可能不需要直接操作 leaf
- 使用更抽象的 API

---

## 需要讨论的问题

1. **evict 操作的本质**：
   - 它是否真的是一个多层操作？
   - 还是可以分解为多个单一层的操作？

2. **radix tree API 的完备性**：
   - 是否有现成的 API 可以设置 leaf 为 LAZY 状态？
   - 是否需要新增 API？

3. **分层的灵活性**：
   - 是否允许某些"底层"的多层操作放在 radix tree 层？
   - 还是严格要求所有多层操作都在 mm_user_utils？

4. **兼容层的需求**：
   - 兼容层需要什么样的接口？
   - 是直接调用底层函数，还是使用高层包装器？

---

## 当前状态

- 已尝试将函数移到 mm_user_utils，但发现实现上有困难
- 已撤销修改，保持函数在 vmm_radix_tree 层
- 需要进一步讨论确定最佳方案

---

## 建议

1. **先确定设计方向**：
   - 讨论上述方案，确定最佳的分层策略
   - 明确 evict 操作的本质和需求

2. **根据设计方向实施**：
   - 如果选择方案 B 或 D，需要先设计新的 API
   - 如果选择方案 C，可以分别处理两个函数

3. **更新文档**：
   - 明确各层的职责和边界
   - 记录设计决策的理由

---

**状态**: 等待进一步讨论和决策