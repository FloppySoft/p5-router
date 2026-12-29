Import("env")
import os
from pathlib import Path

project_dir = Path(env.subst("$PROJECT_DIR"))
profile_name = os.environ.get("AIRTRAP_PROFILE", "").strip() or "airtrap"
profile_dir = project_dir / "profiles" / profile_name

if profile_dir.is_dir():
    env.Append(CPPPATH=[str(profile_dir)])
    inc_dir = profile_dir / "include"
    if inc_dir.is_dir():
        env.Append(CPPPATH=[str(inc_dir)])

    # Compile optional profile sources directly into the link (not an archive)
    # so strong hook overrides always supersede weak defaults in libcore.a.
    src_dir = profile_dir / "src"
    if src_dir.is_dir():
        c_files = sorted(src_dir.glob("*.c"))
        if c_files:
            env.BuildSources(
                str(Path(env.subst("$BUILD_DIR")) / "profile_src"),
                str(src_dir),
                src_filter=[f"+<{f.name}>" for f in c_files],
            )
