// Copyright 2026 NVIDIA Corporation
// SPDX-License-Identifier: Apache-2.0

#include <fmt/format.h>
#include <tsd/core/DataTree.hpp>
#include <tsd/core/Logging.hpp>
#include <tsd/io/serialization.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <filesystem>

namespace {

void printUsage(std::string_view progName)
{
  fmt::print(
      "usage: {} [options] <input.usd|input.usda|input.usdc> [output.tsd]\n",
      progName);
  fmt::print("\n");
  fmt::print("Options:\n");
  fmt::print("  --help, -h              Show this help message\n");
  fmt::print("  --output <file>         Output TSD file\n");
  fmt::print("  -o <file>               Short form of --output\n");
  fmt::print("\n");
  fmt::print("If no output file is provided, the tool writes '<input_stem>.tsd'\n");
  fmt::print("next to the input file.\n");
}

std::string deriveOutputPath(const std::string &inputPath)
{
  std::filesystem::path path(inputPath);
  path.replace_extension(".tsd");
  return path.string();
}

} // namespace

int main(int argc, const char *argv[])
{
  tsd::core::setLogToStderr();

  if (argc < 2) {
    printUsage(argv[0]);
    return 1;
  }

  std::optional<std::string> inputFile;
  std::optional<std::string> outputFile;

  for (int i = 1; i < argc; ++i) {
    const std::string_view arg{argv[i]};

    if (arg == "--help" || arg == "-h") {
      printUsage(argv[0]);
      return 0;
    } else if (arg == "--output" || arg == "-o") {
      if (i + 1 >= argc) {
        tsd::core::logError(
            "Option %s requires a value", std::string(arg).c_str());
        printUsage(argv[0]);
        return 1;
      }
      if (outputFile) {
        tsd::core::logError("Output file specified more than once");
        printUsage(argv[0]);
        return 1;
      }
      outputFile = std::string(argv[++i]);
    } else if (!arg.empty() && arg.front() != '-') {
      if (!inputFile)
        inputFile = std::string(arg);
      else if (!outputFile)
        outputFile = std::string(arg);
      else {
        tsd::core::logError(
            "Unexpected positional argument: %s", std::string(arg).c_str());
        printUsage(argv[0]);
        return 1;
      }
    } else {
      tsd::core::logError("Unknown option: %s", std::string(arg).c_str());
      printUsage(argv[0]);
      return 1;
    }
  }

  if (!inputFile) {
    tsd::core::logError("Missing required input file");
    printUsage(argv[0]);
    return 1;
  }

  if (!outputFile)
    outputFile = deriveOutputPath(*inputFile);

  tsd::core::DataTree tree;
  if (!tsd::io::usdToDataTree(inputFile->c_str(), tree))
    return 1;

  if (!tree.save(outputFile->c_str())) {
    tsd::core::logError("Failed to write DataTree file: %s", outputFile->c_str());
    return 1;
  }

  fmt::print("Wrote DataTree file: {}\n", *outputFile);
  return 0;
}
