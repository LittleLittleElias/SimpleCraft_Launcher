// Version.Merge.h
// SimpleCraft Launcher 1.6.2.6 - 版本 JSON 继承合并 / Maven 库路径
#pragma once
#include "Launcher.Common.h"
#include "Check.Json.h"

// 把 inheritsFrom 链上的父版本合并进 root。
// maxDepth 只防异常数据成环；正常 Forge/Fabric 只有 2 层。
// failOnMissingParent=true 时父 JSON 缺失返回 false；false 时尽量合并已有字段并返回 true。
bool MergeVersionJson(mj::Value& root, const std::wstring& versionId,
                      int maxDepth, bool failOnMissingParent);

// 兼容只有 name + url、没有 downloads 的 Maven 库（Fabric profile 就是这种写法）。
// 成功时返回相对 libraries 目录的路径、完整 URL、sha1、大小。
bool MavenLibraryInfo(const mj::Value& lib, std::wstring& relPath,
                      std::wstring& url, std::wstring& sha1, long long& size);
