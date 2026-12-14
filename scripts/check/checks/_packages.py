"""Third-party headers for native check fixtures: the build's own 3p packages, never the host's."""
import subprocess
from pathlib import Path


def package_include(ctx, marker):
    """The configured packages/include that holds `marker` (e.g. "curl/curl.h"), or None.

    Searches this checkout and, for a linked worktree, its main checkout (which shares the
    configured packages). CI builders have no system Boost or curl development headers."""
    explicit = ctx.options.get("package_include")
    if explicit and (Path(explicit) / marker).is_file():
        return Path(explicit)
    root = Path(ctx.root).resolve()
    roots = [root]
    try:
        common = subprocess.run(["git", "rev-parse", "--path-format=absolute", "--git-common-dir"],
                                cwd=root, capture_output=True, text=True, timeout=5, check=False)
        if common.returncode == 0:
            checkout = Path(common.stdout.strip()).parent
            if checkout != root:
                roots.append(checkout)
    except (OSError, subprocess.TimeoutExpired):
        pass
    for checkout in roots:
        for candidate in [checkout / "build-linux-x86_64/packages/include",
                          *sorted(checkout.glob("build-*/packages/include"))]:
            if (candidate / marker).is_file():
                return candidate
    return None


def include_flags(ctx, marker):
    """-isystem flags for `marker`'s package include dir ([] when only the host can supply it)."""
    found = package_include(ctx, marker)
    return ["-isystem", str(found)] if found else []
