# Swap 函数重构完成

**日期**: 2027-01-02  
**状态**: ✅ 完成

---

## 重构概述

将 swap 相关的两个函数从 `vmm_radix_tree` 层移动到 `mm_user_utils` 层，符合分层设计原则。

---

## 修改内容

### 1. 移除的代码

#### `core/kernel/mm/vmm_radix_tree.c`
- 移除 `vmm_radix_tree_evict_user_leaf` 函数
- 移除 `vmm_radix_tree_scan_user_range` 函数

#### `core/include/rendezvos/mm/vmm_radix_tree.h`
- 移除 `vmm_radix_leaf_info_t` 结构体定义
- 移除 `vmm_radix_tree_evict_user_leaf` 声明
- 移除 `vmm_radix_tree_scan_user_range` 声明

### 2. 新增的代码

#### `core/kernel/mm/mm_user_utils.c`
新增两个函数：

1. **`mm_user_utils_evict_page`**
   - 协调多层操作：have_mapped + unmap + radix tree unbind
   - 使用现有的 radix tree 原语 `vmm_radix_tree_leaf_unbind_range`
   - 遵循 mm_user_utils 的锁模式（假设调用者持有 L0）

2. **`mm_user_utils_scan_range`**
   - 协调多层操作：radix tree 遍历 + 页表查询
   - 使用 radix tree 的 walk 基础设施
   - 遵循 mm_user_utils 的锁模式

#### `core/include/rendezvos/mm/mm_user_utils.h`
- 新增 `mm_user_leaf_info_t` 结构体
- 新增 `mm_user_utils_evict_page` 声明
- 新增 `mm_user_utils_scan_range` 声明

---

## 设计原则的应用

### 分层原则

**Radix tree 层**（保持原语）：
- 提供基本的树操作原语
- `vmm_radix_tree_leaf_unbind_range` - 清除 VALID、设置 LAZY、分离 rmap
- 不直接协调多层操作

**mm_user_utils 层**（编排层）：
- 协调多个层：radix tree + 页表 + PMM
- 使用 radix tree 层提供的原语
- 处理失败时的回滚

### 复用原则

**复用现有原语**：
- 使用 `vmm_radix_tree_leaf_unbind_range` 而不是重新实现
- 使用 `radix_tree_level_walk_t` 进行树遍历
- 不重复造轮子

---

## 锁的使用

### evict_page

```c
// 1. 调用者持有 L0
// 2. 函数内部获取 L2
vmm_radix_tree_lock_range_small_with_big_locked(...)

// 3. 调用 have_mapped（内部获取 vspace_lock）
// 4. 调用 unmap（内部获取 vspace_lock）
// 5. 调用 vmm_radix_tree_leaf_unbind_range（使用已持有的 L2）

// 6. 释放 L2
vmm_radix_tree_unlock_range_small(...)
```

### scan_range

```c
// 同样的锁模式
// 1. 获取 L2
// 2. 使用 walk 基础设施遍历
// 3. 对每个 VALID leaf 调用 have_mapped
// 4. 释放 L2
```

---

## 函数对比

### 旧函数（已移除）

```c
// 在 vmm_radix_tree.c 中
error_t vmm_radix_tree_evict_user_leaf(...)
error_t vmm_radix_tree_scan_user_range(...)
```

**问题**：
- 违反分层原则（多层操作放在 radix tree 层）
- 直接操作 radix tree 内部结构

### 新函数（已添加）

```c
// 在 mm_user_utils.c 中
error_t mm_user_utils_evict_page(...)
error_t mm_user_utils_scan_range(...)
```

**改进**：
- 符合分层原则（多层操作在 mm_user_utils 层）
- 使用 radix tree 层提供的原语
- 复用现有的基础设施

---

## 关键改进

### 1. evict_page 的实现

**旧实现**：
- 直接操作 radix tree leaf
- 手动设置 LAZY 标志
- 手动分离 rmap

**新实现**：
- 使用 `vmm_radix_tree_leaf_unbind_range` 原语
- 该原语自动处理：清除 VALID、设置 LAZY、分离 rmap
- 更简洁、更可靠

### 2. scan_range 的实现

**改进**：
- 使用 `radix_tree_level_walk_t` 基础设施
- 更高效地遍历树
- 跳过空条目

---

## 验证要点

### 1. 功能正确性
- [ ] evict_page 正确驱逐页面
- [ ] scan_range 正确扫描范围
- [ ] swap_info 正确存储在 PTE 中
- [ ] have_mapped 正确返回 swap 信息

### 2. 锁的正确性
- [ ] L0 由调用者持有
- [ ] L2 在函数内部正确获取和释放
- [ ] 没有死锁风险

### 3. 错误处理
- [ ] 失败时正确回滚
- [ ] 错误码正确传播

---

## 后续工作

### 兼容层集成
- [ ] 实现 swap-in 路径
- [ ] 实现 reaper 线程
- [ ] 定义 swap_info 的编码方案

### 测试
- [ ] 单元测试：evict_page 和 scan_range
- [ ] 集成测试：完整的 swap-in/out 流程
- [ ] 压力测试：大量页面的 swap 操作

---

## 总结

这次重构成功地将 swap 函数从 radix tree 层移动到 mm_user_utils 层，符合分层设计原则：

1. **radix tree 层**：提供原语（如 `leaf_unbind_range`）
2. **mm_user_utils 层**：编排多层操作（evict_page、scan_range）
3. **复用现有基础设施**：不重复造轮子

这体现了"复用先于新建"和"正确分层"的重要原则。

---

**重构完成日期**: 2027-01-02  
**状态**: ✅ 完成，等待测试和集成