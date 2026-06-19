#include "js-storage-info.h"

// -----------------------------------------------------------------------------

int JsStorageInfo::mountedVolumesCount()
{
    m_cachedVolumes = QStorageInfo::mountedVolumes();
    return m_cachedVolumes.size();
}

// -----------------------------------------------------------------------------

JsStorageInfo* JsStorageInfo::mountedVolume(int i)
{
    if (i < 0 || i >= m_cachedVolumes.size())
        return nullptr;
    return new JsStorageInfo(m_cachedVolumes.at(i));
}

// -----------------------------------------------------------------------------

JsStorageInfo* JsStorageInfo::root()
{
    return new JsStorageInfo(QStorageInfo::root());
}
