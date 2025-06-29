const std = @import("std");

const srcdir = struct {
    fn getSrcDir() []const u8 {
        return std.fs.path.dirname(@src().file).?;
    }
}.getSrcDir();

pub const include_paths = [_][] const u8 {
    srcdir ++ "/libs/include",
    srcdir ++ "/libs/include/container",
    srcdir ++ "/libs/include/gli",
    srcdir ++ "/libs/VulkanMemoryAllocator/src",
    srcdir ++ "/src",
};

pub const VKRendererLib = struct {
    lib: *std.build.LibExeObjStep,

    const Self = @This();
    pub fn init(b: *std.build.Builder, optimize: std.builtin.Mode, target: std.zig.CrossTarget) !VKRendererLib {
        const lib = b.addStaticLibrary(.{
            .name = "vkrenderer",
            // In this case the main source file is merely a path, however, in more
            // complicated build scripts, this could be a generated file.
            // .root_source_file = .{ .path = "src/main.zig" },
            .target = target,
            .optimize = optimize,
        });

        // var include_paths = std.ArrayList([]const u8).init(b.allocator);
        // try include_paths.append(srcdir ++ "/libs/include");
        // try include_paths.append(srcdir ++ "/libs/include/container");
        // try include_paths.append(srcdir ++ "/libs/include/gli");
        // try include_paths.append(srcdir ++ "/libs/VulkanMemoryAllocator/src");
        // try include_paths.append(srcdir ++ "/src");

        for (include_paths) |path| {
            lib.addIncludePath(path);
        }

		lib.linkLibC();
		lib.linkSystemLibrary("c++");
		lib.linkSystemLibrary("vulkan");

		const flags = [_][] const u8 {
			"-std=c++20", "-pthread", "-D__linux__", "-fno-sanitize=undefined", "-DVKR_LIB"
		};
		lib.addCSourceFiles(
		    &.{
                srcdir ++ "/src/accelerationstructure.cpp",
                srcdir ++ "/src/buffer.cpp",
                srcdir ++ "/src/context.cpp",
                srcdir ++ "/src/descriptorset.cpp",
                srcdir ++ "/src/image.cpp",
                srcdir ++ "/src/img_io.cpp",
                srcdir ++ "/src/pipeline.cpp",
                srcdir ++ "/src/renderer.cpp",
                srcdir ++ "/src/rendergraph.cpp",
                srcdir ++ "/src/rendergraph_parser.cpp",
                srcdir ++ "/src/renderpass.cpp",
                srcdir ++ "/src/swapchain.cpp",
                srcdir ++ "/src/texture.cpp",
                srcdir ++ "/src/vkallocator.cpp"},
		    &flags);

        return .{
            .lib = lib,
        };
    }
};

pub fn build(b: *std.Build) !void {
    const optimize = b.standardOptimizeOption(.{});
    const target = b.standardTargetOptions(.{});

    var lib = try VKRendererLib.init(b, optimize, target);
    defer lib.deinit();

    b.installArtifact(lib.lib);
}


// pub fn build(b: *std.Build) void {
    // const exe = b.addExecutable(.{
    //     .name = "mtstudio",
    //     // In this case the main source file is merely a path, however, in more
    //     // complicated build scripts, this could be a generated file.
    //     .root_source_file = .{ .path = "src/main.zig" },
    //     .target = target,
    //     .optimize = optimize,
    // });

    // b.installArtifact(exe);

    // const run_cmd = b.addRunArtifact(exe);
    // run_cmd.step.dependOn(b.getInstallStep());

    // if (b.args) |args| {
    //     run_cmd.addArgs(args);
    // }

    // const run_step = b.step("run", "Run the app");
    // run_step.dependOn(&run_cmd.step);

    // const unit_tests = b.addTest(.{
    //     .root_source_file = .{ .path = "src/main.zig" },
    //     .target = target,
    //     .optimize = optimize,
    // });

    // const run_unit_tests = b.addRunArtifact(unit_tests);

    // const test_step = b.step("test", "Run unit tests");
    // test_step.dependOn(&run_unit_tests.step);
// }
