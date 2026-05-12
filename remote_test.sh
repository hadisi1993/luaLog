#!/bin/bash
# luaLog 远程测试脚本
# 在远程服务器 192.168.65.128 上执行

set -e  # 遇到错误立即退出

echo "========================================="
echo "luaLog 测试环境验证"
echo "========================================="

# 1. 环境信息
echo ""
echo "=== 步骤1: 检查环境信息 ==="
echo "操作系统:"
uname -a
cat /etc/os-release | head -5

echo ""
echo "编译器版本:"
gcc --version | head -1
g++ --version | head -1

echo ""
echo "CMake版本:"
cmake --version | head -1

# 2. 清理并构建
echo ""
echo "=== 步骤2: 清理并重新构建 ==="
cd /home/wzq/luaLog
rm -rf build
echo "开始CMake配置..."
cmake -B build -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="-Wall -Wextra -Werror"

echo "开始编译..."
START_TIME=$(date +%s)
cmake --build build -j$(nproc)
END_TIME=$(date +%s)
BUILD_TIME=$((END_TIME - START_TIME))
echo "编译完成，耗时: ${BUILD_TIME}秒"

# 3. 运行所有测试
echo ""
echo "=== 步骤3: 运行完整测试套件 ==="
cd build
ctest --output-on-failure --verbose

# 4. 运行新增的并发测试
echo ""
echo "=== 步骤4: 运行并发测试 ==="
ctest --output-on-failure -R ConcurrentLogging -V

# 5. 运行新增的异常处理测试
echo ""
echo "=== 步骤5: 运行异常处理测试 ==="
ctest --output-on-failure -R ErrorHandling -V

# 6. 并发压力测试
echo ""
echo "=== 步骤6: 并发压力测试（10次运行） ==="
PASS_COUNT=0
for i in {1..10}; do
  echo "并发测试运行 #$i"
  if ./tests/test_concurrent_logging; then
    PASS_COUNT=$((PASS_COUNT + 1))
  else
    echo "并发测试失败于第 $i 次运行"
    exit 1
  fi
done
echo "并发压力测试: $PASS_COUNT/10 次通过"

# 7. 运行示例程序
echo ""
echo "=== 步骤7: 运行示例程序 ==="
cd ..
echo "运行 basic_usage..."
time ./build/examples/basic_usage

# 8. 检查日志输出
echo ""
echo "=== 步骤8: 检查日志输出 ==="
if [ -d logs ]; then
  echo "日志文件列表:"
  ls -lh logs/
  echo ""
  echo "日志内容预览:"
  head -20 logs/test.log 2>/dev/null || echo "日志文件不存在"
fi

# 9. 代码格式检查
echo ""
echo "=== 步骤9: 代码格式检查 ==="
if command -v clang-format &> /dev/null; then
  find src include -name "*.cpp" -o -name "*.hpp" | xargs clang-format --dry-run -Werror 2>&1 || echo "格式检查完成"
else
  echo "clang-format 未安装，跳过格式检查"
fi

# 10. 静态分析
echo ""
echo "=== 步骤10: 静态分析 ==="
if command -v clang-tidy &> /dev/null; then
  clang-tidy src/*.cpp -- -Iinclude -std=c++20 2>&1 | head -50 || echo "静态分析完成"
else
  echo "clang-tidy 未安装，跳过静态分析"
fi

# 生成测试报告
echo ""
echo "========================================="
echo "测试完成！"
echo "========================================="
echo "构建时间: ${BUILD_TIME}秒"
echo "并发测试: $PASS_COUNT/10 次通过"
echo ""
echo "所有测试已完成，请查看上述输出以确认结果。"
