"""#1734 actual cache source admission, bounded callback demand and handoff."""
from pathlib import Path
import subprocess
from checks._admission_fixture import body, header, execute

NAME = "experience-cache-admission"
STAGE = "source"
DESCRIPTION = "experience cache actual source: bounded cache/fetch/callbacks and retained typed write operations"
GUARDS = "Refused cache demand consumes a callback, fabricates missing data, or grows another listener queue."


def fixture(root):
    root = Path(root)
    source = (root / "indra/llmessage/llexperiencecache.cpp").read_text()
    declarations = (root / "indra/llmessage/llexperiencecache.h").read_text()
    methods = "\n".join(body(source, marker) for marker in (
        "LLExperienceCache::LLExperienceCache()", "LLExperienceCache::~LLExperienceCache()",
        "void LLExperienceCache::importFile(", "void LLExperienceCache::exportFile(",
        "void LLExperienceCache::eraseCacheEntry(", "bool LLExperienceCache::storeExperience(",
        "void LLExperienceCache::processExperience(", "void LLExperienceCache::prunePending(",
        "bool LLExperienceCache::isRequestPending(", "bool LLExperienceCache::ensureIdle(",
        "bool LLExperienceCache::fetch(", "void LLExperienceCache::eraseExpired(",
        "void LLExperienceCache::rebuildRequests(", "void LLExperienceCache::insert(",
        "void LLExperienceCache::requestExperiencesCoro(", "void LLExperienceCache::requestExperiences()",
        "LLAdmission LLExperienceCache::get(const LLUUID& key, const ExperienceGetFn_t& slot)\n",
        "LLAdmission LLExperienceCache::get(const LLUUID& key, const ExperienceGetFn_t& slot,\n",
        "void LLExperienceCache::deliverCallbacks(",
    ))
    # The complete operation factories, callback/transport state machine and all
    # public entry points are contiguous. No handwritten duplicate algorithm.
    operations = source[source.index("namespace\n{\nLLSD experienceFailure(short code"):
                        source.index("// Return time to retry a request")]
    manager = (root / "indra/llmessage/llcoproceduremanager.h").read_text()
    template = (root / "scripts/check/experience_cache_admission_fixture.cpp.in").read_text()
    template = template.replace("@ADMISSION@", header(root / "indra/llcommon/lladmission.h"))
    template = template.replace("@CLASS@", body(declarations, "class LLExperienceCache:").replace("private:", "public:") + ";")
    template = template.replace("@PAYLOAD@", header(root / "indra/llmessage/lladmissionutil.h"))
    template = template.replace("@FACTORY@", body(manager, "class CoProcedureFactory") + ";")
    template = template.replace("@KIND@", body(manager, "enum class WorkClass") + ";")
    constants = source[source.index("const std::string LLExperienceCache::PRIVATE_KEY"):
                       source.index("//=========================================================================", source.index("bool LLExperienceCache::sShutdown"))]
    return template.replace("@CONSTANTS@", constants).replace("@METHODS@", methods).replace("@OPERATIONS@", operations)


def boost_include(ctx):
    """Use configured headers without depending on the invoking shell's flags."""
    explicit = ctx.options.get("boost_include")
    if explicit:
        return ["-I" + explicit]
    root = Path(ctx.root).resolve()
    roots = [root]
    try:
        common = subprocess.run(
            ["git", "rev-parse", "--path-format=absolute", "--git-common-dir"],
            cwd=root, capture_output=True, text=True, timeout=5, check=False)
        if common.returncode == 0:
            # A linked worktree shares configured packages with its main checkout.
            checkout = Path(common.stdout.strip()).parent
            if checkout != root:
                roots.append(checkout)
    except (OSError, subprocess.TimeoutExpired):
        pass  # The compiler can still find an installed system Boost.
    for checkout in roots:
        preferred = checkout / "build-linux-x86_64/packages/include"
        candidates = [preferred, *sorted(checkout.glob("build-*/packages/include"))]
        for candidate in candidates:
            if (candidate / "boost/function.hpp").is_file():
                return ["-I" + str(candidate)]
    return []


def run(ctx, result):
    include = boost_include(ctx)
    execute(ctx, result, fixture(ctx.root), "experience", include)
    result.summary = "actual cache + public writes: count/bytes, source/refusal ownership, reentry/OOM, model refill, terminal failures, bounded positive-local retries; real Boost callbacks, inert transport"
