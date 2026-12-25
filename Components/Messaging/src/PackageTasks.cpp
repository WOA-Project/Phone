/*++

Module Name:

    PackageTasks.cpp

Abstract:

    Messaging.Tasks.dll: the two tasks that the manifest names. Windows starts them by class, when
    the app came with Windows and when a new version was installed. The other tasks run in
    Messaging.exe.

Environment:

    Windows Runtime component, ARM64 (C++/CX)

--*/

#include "Tasks.h"

using Windows::ApplicationModel::Background::BackgroundTaskDeferral;
using Windows::ApplicationModel::Background::IBackgroundTask;
using Windows::ApplicationModel::Background::IBackgroundTaskInstance;

namespace Microsoft
{
namespace Apps
{
namespace Messaging
{
static void
Finish(Task<void> work,
       IBackgroundTaskInstance ^instance)
{
    Platform::Agile<BackgroundTaskDeferral> deferral(instance->GetDeferral());
    work.then(
        [deferral](Task<void> done)
        {
            try
            {
                done.get();
            }
            catch (Platform::Exception ^error)
            {
                Note((L"task of the package " + std::to_wstring(error->HResult)).c_str());
            }
            deferral->Complete();
        });
}

namespace Internal
{
namespace BackgroundTasks
{
public

ref class PreInstalledConfigBackgroundTask sealed : IBackgroundTask
{
  public:
    virtual void
    Run(IBackgroundTaskInstance ^taskInstance)
    {
        Note(L"first setup");
        Finish(SetUp(), taskInstance);
    }
};
} // namespace BackgroundTasks
} // namespace Internal

namespace External
{
public

ref class RemovePrivateDataBackgroundTask sealed : IBackgroundTask
{
  public:
    virtual void
    Run(IBackgroundTaskInstance ^taskInstance)
    {
        Note(L"new version");
        Finish(RemovePrivateData(), taskInstance);
    }
};
} // namespace External
} // namespace Messaging
} // namespace Apps
} // namespace Microsoft
