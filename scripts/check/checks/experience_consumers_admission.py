"""Actual expcache source consumers: retained payload, weak UI and one Block source."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
from checks.experience_cache_admission import boost_include
NAME = "experience-consumers-admission"
STAGE = "source"
DESCRIPTION = "expcache consumers charge retained owners, guard weak callbacks and retain one refused Block action"
GUARDS = "Owning callback uncharged, dead UI accessed, error fabricates model state, or Block refusal/retry loses ownership."


def fixture(root):
    root = Path(root)
    message = (root / "indra/newview/llviewermessage.cpp").read_text()
    url = (root / "indra/llui/llurlentry.cpp").read_text()
    rlv = (root / "indra/newview/rlvhandler.cpp").read_text()
    methods = [body(message, 'void experienceConsumerNotice('),
               body(message, 'struct ExperienceBlockSource') + ';',
               'ExperienceBlockSource experienceBlockSource;',
               'LLAdmission admitExperienceBlock(const LLUUID&); void showExperienceBlockRetry();',
               body(message, 'void experiencePermissionBlock('),
               body(message, 'LLAdmission admitExperienceBlock(const LLUUID& experience) try'),
               body(message, 'bool retryExperienceBlock('),
               body(message, 'void showExperienceBlockRetry() try'),
               body(message, 'void requestExperienceBlock('),
               body(message, 'void process_script_experience_details('),
               body(message, 'LLAdmission requestScriptExperienceDetails(')]
    methods += [body(url, x) for x in ('LLUrlEntryExperienceProfile::~LLUrlEntryExperienceProfile(',
                                      'std::string LLUrlEntryExperienceProfile::getLabel(',
                                      'void LLUrlEntryExperienceProfile::onExperienceDetails(')]
    methods += [body(rlv, x) for x in ('void RlvHandler::onExperienceAttach(', 'void RlvHandler::onExperienceEvent(')]
    for filename, marker in (
        ('llpreviewscript.cpp', 'void LLLiveLSLEditor::setAssociatedExperience('),
        ('llsidepaneliteminfo.cpp', 'void LLSidepanelItemInfo::setAssociatedExperience('),
        ('llpanelgroupexperiences.cpp', 'void LLPanelGroupExperiences::groupExperiencesResults('),
        ('llpanelexperiencepicker.cpp', 'void LLPanelExperiencePicker::processResponse(')):
        methods.append(body((root / 'indra/newview' / filename).read_text(), marker))
    # No unguarded cache-retained raw-this getter remains in these callers.
    for filename in ('llpreviewscript.cpp', 'llpanelexperiencelog.cpp', 'llpanelexperiences.cpp', 'llpanelexperiencepicker.cpp'):
        source = (root / 'indra/newview' / filename).read_text()
        assert 'llRequestExperienceRefresh(' in source
        assert 'boost::bind(&LLLiveLSLEditor::buildExperienceList, this)' not in source
        assert 'LLExperienceCache::instance().get(waiting_id,' not in source
        assert 'boost::bind(&LLPanelExperiences::sortExperiencesList, this)' not in source
        assert 'LLExperienceCache::instance().get(experience_id, boost::bind(&LLPanelExperiencePicker::onBtnFind, this))' not in source
    unit = (root / 'scripts/check/experience_consumers_admission_fixture.cpp.in').read_text()
    declaration = body((root / 'indra/llui/llurlentry.h').read_text(), 'class LLUrlEntryExperienceProfile :').replace('private:', 'public:') + ';'
    return unit.replace('@ADMISSION@', header(root / 'indra/llcommon/lladmission.h')).replace(
        '@PAYLOAD@', header(root / 'indra/llmessage/lladmissionutil.h')).replace(
        '@READ_HELPER@', header(root / 'indra/newview/llexperienceconsumer.h')).replace(
        '@URL_CLASS@', declaration).replace('@METHODS@', '\n\n'.join(methods))


def run(ctx, result):
    include = boost_include(ctx)
    execute(ctx, result, fixture(ctx.root), 'experience-consumers', include)
    result.summary = 'actual source: retained-capacity charge, weak/synchronous/throwing callbacks, bounded URL observers, one Block slot/refusal/retry/cancel/error'
