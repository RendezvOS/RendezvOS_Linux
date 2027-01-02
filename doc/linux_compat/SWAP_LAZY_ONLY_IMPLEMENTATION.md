# Swap 机制实现：LAZY-only 方案（无 PAGE_ENTRY_SWAP 标志）

**日期**: 2027-01-02  
**状态**: 实现完成  
**方案**: 不使用 PAGE_ENTRY_SWAP 标志，仅使用 LAZY + PTE paddr 字段存储 swap 信息

---

## 设计决策

### 核心思路

**不使用单独的 SWAP 标志位**，而是：
1. Radix tree 只知道 LAZY/VALID 状态
2. Swap 信息完全存储在 PTE 的 paddr 字段中
3. 兼容层通过 `have_mapped` 获取 swap 信息
4. 不需要在 core 层面区分"从未分配"和"已换出"

### 状态表示

| VALID | LAZY | PTE paddr | 含义 |
|-------|------|-----------|------|
| 1 | 0 | ppn | 正常映射页面 |
| 0 | 1 | 0 | 从未分配（需要 lazy fill） |
| 0 | 1 | 非零 | 已换出（需要 swap-in） |

---

## 已完成的修改

### 1. 撤销 PAGE_ENTRY_SWAP 相关代码

#### 1.1 `core/include/common/mm.h`

**移除**：
- `PAGE_ENTRY_SWAP` 枚举值
- `entry_flags_rm_sw_flags()` 中的 SWAP 掩码

```c
// 修改前
PAGE_ENTRY_SWAP = (1ULL << 60),
PAGE_ENTRY_LAZY = (1ULL << 61),

// 修改后
PAGE_ENTRY_LAZY = (1ULL << 61),
```

```c
// 修改前
return clear_mask_u64(f,
                      PAGE_ENTRY_REMAP | PAGE_ENTRY_LAZY |
                              PAGE_ENTRY_COW | PAGE_ENTRY_SWAP);

// 修改后
return clear_mask_u64(f,
                      PAGE_ENTRY_REMAP | PAGE_ENTRY_LAZY | PAGE_ENTRY_COW);
```

#### 1.2 `core/kernel/mm/vmm_radix_tree.c`

**移除** `radix_l3_undeletable()` 中的 SWAP 检查：

```c
// 修改前
return (node->flags & ((ENTRY_FLAGS_t)PAGE_ENTRY_VALID
                       | (ENTRY_FLAGS_t)PAGE_ENTRY_SWAP)) != 0;

// 修改后
return (node->flags & (ENTRY_FLAGS_t)PAGE_ENTRY_VALID) != 0;
```

#### 1.3 `core/kernel/mm/mm_user_utils.c`

**移除** `fill_page_with_exist_range()` 中的 SWAP 拒绝逻辑：

```c
// 移除这段代码
if (radix_flags & (ENTRY_FLAGS_t)PAGE_ENTRY_SWAP) {
    err = -E_IN_PARAM;
    goto out_unlock_l2;
}
```

### 2. 修改 C2 函数（原子驱逐）

#### 2.1 函数签名变更

**文件**: `core/include/rendezvos/mm/vmm_radix_tree.h`

```c
// 修改前
error_t vmm_radix_tree_evict_user_leaf(struct map_handler* handler, VSpace* vs,
                                       vaddr va, ppn_t* ppn_out,
                                       ENTRY_FLAGS_t* flags_out);

// 修改后
error_t vmm_radix_tree_evict_user_leaf(struct map_handler* handler, VSpace* vs,
                                       vaddr va, u64 swap_info,
                                       ppn_t* ppn_out,
                                       ENTRY_FLAGS_t* flags_out);
```

**新增参数**: `u64 swap_info` - 要存储在 PTE paddr 字段中的 swap 信息

#### 2.2 实现变更

**文件**: `core/kernel/mm/vmm_radix_tree.c`

**关键修改**：

1. **使用 unmap 存储 swap_info**：
```c
// 修改前
ppn_t unmap_ppn = unmap(vs, vpn, 0, handler);

// 修改后
ppn_t unmap_ppn = unmap(vs, vpn, swap_info, handler);
```

2. **设置 LAZY 而不是 SWAP**：
```c
// 修改前
ENTRY_FLAGS_t new_flags = leaf->flags;
new_flags &= ~PAGE_ENTRY_VALID;
new_flags |= PAGE_ENTRY_SWAP;
leaf->flags = new_flags;

// 修改后
ENTRY_FLAGS_t new_flags = leaf->flags;
new_flags &= ~PAGE_ENTRY_VALID;
new_flags |= PAGE_ENTRY_LAZY;
leaf->flags = new_flags;
```

### 3. have_mapped 的修改（保留）

**文件**: `core/kernel/mm/map_handler.c`

**功能**: 当 VALID=0 且 paddr!=0 时，返回负的物理地址

```c
if (!(entry_flags & PAGE_ENTRY_VALID)) {
    if (L3_entry_addr(L3_E) != 0) {
        // Swap 信息：返回负的物理地址
        ppn = -L3_entry_addr(L3_E);
    } else {
        // 从未分配
        ppn = -E_REND_NOFOUND;
    }
    goto have_mapped_unlock;
}
```

**跨架构兼容性**: 使用 `L3_entry_addr()` 宏自动适配不同架构的位域布局

### 4. 文档更新

#### 4.1 `core/include/rendezvos/mm/map_handler.h`

更新了 `have_mapped` 的文档注释，说明返回值的三种情况。

#### 4.2 `core/docs/v0.1/full/02-内存管理/02-02-虚拟地址空间与页表.md`

更新了 §7.3 的 `have_mapped` 说明，详细描述 swap 机制。

---

## 使用流程

### Swap-out 流程

```c
// 1. 兼容层调用 C2 驱逐页面
u64 swap_info = SWAP_SLOT_BASE + slot_id;  // 兼容层定义的 swap 信息
ppn_t ppn;
ENTRY_FLAGS_t flags;

error_t err = vmm_radix_tree_evict_user_leaf(handler, vs, va, swap_info, 
                                             &ppn, &flags);
if (err != REND_SUCCESS) {
    // 处理错误
    return err;
}

// 2. 获取页面引用（如果需要）
pmm_change_pages_ref(pmm, ppn, 1, true);

// 3. 写入 swap 设备
write_to_swap(swap_info, ppn, PAGE_SIZE);

// 4. 释放页面引用
pmm_free(pmm, ppn, 1);
```

### Swap-in 流程

```c
// 1. Fault 发生时，兼容层检查页面状态
ppn_t result = have_mapped(vs, vpn, &flags, &level, false, handler);

if (result >= 0) {
    // 页面已映射（不应该发生）
    handle_error(-E_INNER_ERROR);
} else if (result >= -1040 && result <= -1024) {
    // 错误码
    handle_error(result);
} else if (result == -E_REND_NOFOUND) {
    // 从未分配，执行 lazy fill
    lazy_fill(vs, vpn);
} else {
    // Swap 信息：物理地址 = -result
    u64 swap_info = -(u64)result;
    
    // 2. 从 swap 设备读取
    ppn_t new_ppn = allocate_zeroed_page();
    read_from_swap(swap_info, new_ppn, PAGE_SIZE);
    
    // 3. Bind 新页面
    vmm_radix_tree_leaf_bind_range(vs, VADDR(vpn), new_ppn, 1, flags);
    
    // 4. 映射到用户 VA
    map(vs, new_ppn, vpn, 3, flags, handler);
}
```

---

## 优点

1. **简化 core 实现**：
   - 不需要新增 PAGE_ENTRY_SWAP 标志
   - Radix tree 逻辑更简单（只区分 LAZY/VALID）
   - 减少了需要修改的代码量

2. **PTE 作为唯一存储**：
   - Swap 信息存储在 PTE paddr 字段
   - 不需要单独的 swap table（在 core 层面）
   - 兼容层可以自由选择如何编码 swap_info

3. **跨架构兼容性**：
   - 使用 `L3_entry_addr()` 宏自动适配位域布局
   - x86_64 和 aarch64 都能正常工作

4. **向后兼容**：
   - 不影响现有的 LAZY 语义
   - 不影响其他使用 have_mapped 的代码

---

## 注意事项

1. **兼容层负责解释 swap_info**：
   - Core 只存储和返回原始值
   - 兼容层决定如何编码（slot ID、物理地址、设备+offset 等）

2. **避免与错误码冲突**：
   - 错误码范围：[-1040, -1024]
   - swap_info 应该编码为远离这个范围的值
   - 建议使用 `SWAP_SLOT_BASE = 2048` 或更大

3. **radix_l3_undeletable 不再保护 swap 页面**：
   - LAZY 页面可以被删除
   - 兼容层需要在 munmap/exit 时清理 swap 资源
   - 否则可能导致 swap 资源泄漏

4. **fill_page_with_exist_range 不区分 swap**：
   - 该函数只处理 LAZY 页面
   - 兼容层需要在调用前先检查是否是 swap 页面
   - 如果是 swap 页面，应该走 swap-in 路径

---

## 后续工作

1. **兼容层实现**：
   - 定义 swap_info 的编码方案
   - 实现 swap table（如果需要）
   - 实现 swap-in/swap-out 路径
   - 实现 reaper 线程

2. **测例**：
   - 用户态测例：触发 swap，验证 swap-in/out 正确性
   - Server 测例：验证 reaper 线程的 FSM 行为

3. **性能优化**（可选）：
   - 冷/热页面区分：A 位（访问跟踪）已在 core 落地（commit `f6519b8`）——
     `PAGE_ENTRY_ACCESSED`（bit60，软件区）+ `have_mapped` 的 `entry_flags_out`
     in-out mask（读出的同时可清硬件位）+ `arch_entry_clear_accessed`；
     D 位（脏跟踪，换写回判据）仍 deferred
   - 优化 C3 扫描函数的锁粒度

---

## 相关文件清单

### 已修改的文件

1. `core/include/common/mm.h` - 移除 PAGE_ENTRY_SWAP
2. `core/kernel/mm/vmm_radix_tree.c` - 修改 C2 实现，移除 SWAP 检查
3. `core/kernel/mm/mm_user_utils.c` - 移除 SWAP 拒绝逻辑
4. `core/include/rendezvos/mm/vmm_radix_tree.h` - 更新 C2 函数签名
5. `core/kernel/mm/map_handler.c` - have_mapped 的 swap 支持（保留）
6. `core/include/rendezvos/mm/map_handler.h` - 更新 have_mapped 文档
7. `core/docs/v0.1/full/02-内存管理/02-02-虚拟地址空间与页表.md` - 更新文档

### 需要创建的文件

1. 兼容层的 swap 表实现
2. 兼容层的 swap-in/swap-out 路径
3. Reaper 线程实现
4. 测例

---

## 总结

LAZY-only 方案通过以下方式简化了 swap 机制的 core 实现：

1. **不新增标志位**：复用现有的 LAZY 状态
2. **PTE 作为存储**：swap 信息直接存储在 PTE paddr 字段
3. **兼容层负责解释**：core 只提供机制，策略在兼容层

这种设计减少了 core 的复杂度，同时保持了灵活性和跨架构兼容性。