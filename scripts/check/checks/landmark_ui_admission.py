"""Actual landmark floater/panel methods and favorite create/copy branches."""
from pathlib import Path
from checks._admission_fixture import body, execute
from checks.landmark_source_admission import fixture as receipt_fixture
NAME = 'landmark-ui-admission'
STAGE = 'source'
DESCRIPTION = 'Actual landmark UI admission, weak completion, prefix adoption and star rollback'
GUARDS = 'Refusal closes/clears UI, accepted unknown create repeats, late completion discards newer draft, star fills before acceptance.'


def fixture(root):
    source = (root / 'indra/newview/llfloatercreatelandmark.cpp').read_text()
    methods = '\n'.join(body(source, 'void LLFloaterCreateLandmark::' + marker + '(') for marker in (
        'landmarkCreated', 'requestLandmark', 'requestFolder', 'onSaveClicked', 'onCommitTextChanges', 'onCancelClicked'))
    methods += '\n' + body((root / 'indra/newview/llpanelplaces.cpp').read_text(), 'void LLPanelPlaces::onSaveButtonClicked(')
    host = receipt_fixture(root).split('void reset()')[0]
    host = host.replace('static bool saveLandmark(', 'static void createLandmarkHere(); static bool createLandmarkHere(const std::string&,const std::string&,const LLUUID&,const LLPointer<LLInventoryCallback>& = LLPointer<LLInventoryCallback>());\n static bool saveLandmark(')
    host = host.replace('bool operator==(LLUUID b)', 'void setNull(){value=0;} bool operator==(LLUUID b)')
    host = host.replace('T* operator->()', 'bool isNull()const{return !p;} bool notNull()const{return p;} T* operator->()')
    host = host.replace('const LLUUID& getUUID()', 'LLUUID getAssetUUID()const{return id;} const LLUUID& getUUID()')
    host = host.replace('struct LLInventoryModel {', '''namespace LLFolderType{enum EType{FT_NONE,FT_FAVORITE,FT_LANDMARK};}
using inventory_func_type=std::function<void(const LLUUID&)>;
int categoryRequests=0;LLAdmission::Code categoryCode=LLAdmission::Code::Busy;inventory_func_type categoryCallback;
struct LLInventoryModel {''')
    host = host.replace('LLInventoryItem original; bool category=true;', '''LLInventoryItem original; bool category=true;
 LLUUID findCategoryUUIDForType(LLFolderType::EType){return 5;}
 LLAdmission createNewCategory(LLUUID,LLFolderType::EType,const std::string&,const inventory_func_type& cb){
 ++categoryRequests;if(categoryCode!=LLAdmission::Code::Accepted)return LLAdmission::refused(categoryCode);categoryCallback=cb;return LLAdmission::admitted();}''')
    host = host.replace('struct Agent{', 'struct Agent{LLUUID getID(){return 1;}LLUUID getSessionID(){return 2;}')
    host = host.replace('struct LLSD{std::string value;', 'struct LLSD{LLUUID id;LLUUID asUUID()const{return id;} std::string value;')
    template = (root / 'scripts/check/landmark_ui_admission_fixture.cpp.in').read_text().replace('@HOST@', host).replace('@METHODS@', methods)
    actions = (root / 'indra/newview/lllandmarkactions.cpp').read_text()
    template = template.replace('@CREATEWRAP@', body(actions, 'bool LLLandmarkActions::createLandmarkHere(') + '\n' + body(actions, 'void LLLandmarkActions::createLandmarkHere()'))
    star = (root / 'indra/newview/ssnewuiplace.cpp').read_text()
    callback = body(star, '    const auto made  =') + ';'
    hold = body(star, '    const auto   holdAs    =') + ';'
    branches = []
    for name in ('MakeFavourite', 'CopyLandmark'):
        block = body(star, '        case ssplace::StarDo::' + name + ':')
        branches.append(block[block.index('{'):])
    template = template.replace('@MADE@', callback).replace('@HOLD@', hold)
    template = template.replace('@MAKE@', branches[0]).replace('@COPY@', branches[1])
    template = template.replace('@HELD@', body(star, 'bool held('))
    # The fixture executes the exact branches, not the unrelated place index or
    # legacy move branches. Guard the original dispatcher entry as well.
    entry = body(star, 'void SSNewUIPlace::starClick(')
    if 'if (s->favoriteCreatePending) return;' not in entry:
        raise ValueError('accepted unknown prefix must gate the original star dispatcher')
    prefix = entry[entry.index('    if (s->favoriteCreatePending &&'):entry.index('    if (s->shown)')]
    template = template.replace('@STARPREP@', prefix)
    return template


def run(ctx, result):
    execute(ctx, result, fixture(Path(ctx.root)), 'landmark-ui', ['-Wno-unused-parameter'])
    result.summary = 'actual floater/panel methods + star create/copy blocks: refusal keeps draft/open/star, UUID adoption and explicit reask, late draft/dead weak handle, accepted-prefix local OOM, pending folder ID and delete refusal; UI/model/primitive boundaries inert'
