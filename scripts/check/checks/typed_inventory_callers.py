"""Changed UI producer bodies compiled with actual nodiscard admission contract."""
from pathlib import Path
from checks._admission_fixture import body, header, execute
NAME = 'typed-inventory-callers'
STAGE = 'source'
DESCRIPTION = 'typed favorites/thumbnail/gesture/link producers: draft gates, retained prefixes and phase callbacks'
GUARDS = 'Ignored nodiscard writes, optimistic model publication, lost unsent clipboard/draft, recreation after accepted link prefix.'


def run(ctx, result):
    root=Path(ctx.root); base=root/'indra/newview'
    source=(root/'scripts/check/typed_inventory_callers_fixture.cpp.in').read_text()
    text={name:(base/name).read_text() for name in ('llfavoritesbar.cpp','llfloatergesture.cpp','llfloaterlinkreplace.cpp','llfloaterchangeitemthumbnail.cpp','llviewerinventory.h','llviewerinventory.cpp')}
    parts={
        'ADMISSION':header(root/'indra/llcommon/lladmission.h'),
        'CALLBACK_BASE':body(text['llviewerinventory.h'],'class LLInventoryCallback :')+';',
        'CALLBACK_FUNCTION':body(text['llviewerinventory.h'],'class LLBoostFuncInventoryCallback:')+';',
        'LINK_ONCE':body(text['llfloaterlinkreplace.cpp'],'class LLLinkReplaceOnceCallback :')+';',
        'LINK_CLASS':body((base/'llfloaterlinkreplace.h').read_text(),'class LLFloaterLinkReplace :').replace('private:','public:').replace('public LLFloater, LLEventTimer','public LLFloater, public LLEventTimer')+';',
        'FAVORITE_CALLBACK':body(text['llfavoritesbar.cpp'],'class LLItemCopiedCallback :')+';',
        'GESTURE_CALLBACKS':'\n'.join(body(text['llfloatergesture.cpp'],m)+';' for m in ('class GestureShowCallback :','class GestureCopiedCallback :')),
        'NOTICE':body(text['llviewerinventory.cpp'],'bool inventory_operation_admitted('),
        'FAVORITES':'\n'.join(body(text['llfavoritesbar.cpp'],m) for m in (
            'void LLFavoritesBarCtrl::handleNewFavoriteDragAndDrop(', 'bool LLFavoritesBarCtrl::onRenameCommit(',
            'void LLFavoritesBarCtrl::pasteFromClipboard()', 'void LLFavoritesOrderStorage::saveItemsOrder(')),
        'GESTURES':'\n'.join(body(text['llfloatergesture.cpp'],m) for m in (
            'void LLFloaterGesture::onClickNew()', 'void LLFloaterGesture::onGestureRename(', 'void LLFloaterGesture::onCopyPasteAction(')),
        'THUMBNAILS':body(text['llfloaterchangeitemthumbnail.cpp'],'bool submitThumbnailChange(')+'\n'+ '\n'.join(body(text['llfloaterchangeitemthumbnail.cpp'],m) for m in (
            'void LLFloaterChangeItemThumbnail::onUploadComplete(',
            'void LLFloaterChangeItemThumbnail::setThumbnailId(const LLUUID &new_thumbnail_id)',
            'void LLFloaterChangeItemThumbnail::setThumbnailId(const LLUUID& new_thumbnail_id, const LLUUID& task_id, const LLUUID& inv_obj_id)',
            'void LLFloaterChangeItemThumbnail::setThumbnailId(const LLUUID& new_thumbnail_id, const LLUUID& inv_obj_id, LLInventoryObject* obj)')), 
        'LINK_METHODS':'\n'.join(body(text['llfloaterlinkreplace.cpp'],m) for m in (
            'LLFloaterLinkReplace::LLFloaterLinkReplace(', 'LLFloaterLinkReplace::~LLFloaterLinkReplace()',
            'void LLFloaterLinkReplace::onSourceItemDrop(', 'void LLFloaterLinkReplace::onTargetItemDrop(',
            'void LLFloaterLinkReplace::checkEnableStart()', 'void LLFloaterLinkReplace::onStartClicked()', 'void LLFloaterLinkReplace::onStartClickedResponse(',
            'void LLFloaterLinkReplace::linkCreatedCallback(', 'void LLFloaterLinkReplace::itemRemovedCallback(',
            'void LLFloaterLinkReplace::decreaseOpenItemCount()', 'void LLFloaterLinkReplace::failReplacement(', 'void LLFloaterLinkReplace::pauseAdmission(',
            'bool LLFloaterLinkReplace::keepAdmission(', 'void LLFloaterLinkReplace::continueReplacements()',
            'bool LLFloaterLinkReplace::tick()', 'void LLFloaterLinkReplace::processBatch(')),
    }
    for name,value in parts.items(): source=source.replace('@'+name+'@',value)
    execute(ctx,result,source,'typed-ui',('-Wno-unused-parameter','-Wno-reorder','-Wno-sign-compare'))
    result.summary='actual nodiscard source bodies: refused draft/model gates, clipboard suffix, weak callback, bounded link phases, no accepted-prefix replay'
