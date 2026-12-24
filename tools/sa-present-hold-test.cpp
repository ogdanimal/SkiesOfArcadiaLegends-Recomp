// Aurora's held present (webgpu/present_hold.hpp, Android only) against a driver made up here: order of the calls, what
// flushes a held present, and what becomes of one that fails.
// clang++ -std=c++20 -D__ANDROID__ -I<Vulkan-Headers>/include -I<aurora>/lib tools/sa-present-hold-test.cpp -o t && ./t
#include "webgpu/present_hold.hpp"

#include <string>

static std::string calls;
static VkResult next_present = VK_SUCCESS;
static VkSwapchainKHR handle(uintptr_t n) { return (VkSwapchainKHR)n; }

static VkResult fake_present(VkQueue, const VkPresentInfoKHR* i)
{
  calls += "P" + std::to_string(i->pImageIndices[0]) + " ";
  const VkResult r = next_present;
  next_present = VK_SUCCESS;
  return r;
}
static VkResult fake_acquire(VkDevice, VkSwapchainKHR, uint64_t, VkSemaphore, VkFence, uint32_t*) { calls += "A "; return VK_SUCCESS; }
static void fake_destroy(VkDevice, VkSwapchainKHR, const VkAllocationCallbacks*) { calls += "D "; }
static VkResult fake_create(VkDevice, const VkSwapchainCreateInfoKHR*, const VkAllocationCallbacks*, VkSwapchainKHR*) { calls += "C "; return VK_SUCCESS; }
static VkResult fake_idle(VkDevice) { calls += "I "; return VK_SUCCESS; }
static VkResult fake_submit(VkQueue, uint32_t, const VkSubmitInfo*, VkFence) { calls += "S "; return VK_SUCCESS; }

static PFN_vkVoidFunction fake_proc(VkInstance, const char* n)
{
  const std::string s = n;
  if (s == "vkQueuePresentKHR") return (PFN_vkVoidFunction)&fake_present;
  if (s == "vkAcquireNextImageKHR") return (PFN_vkVoidFunction)&fake_acquire;
  if (s == "vkDestroySwapchainKHR") return (PFN_vkVoidFunction)&fake_destroy;
  if (s == "vkCreateSwapchainKHR") return (PFN_vkVoidFunction)&fake_create;
  if (s == "vkDeviceWaitIdle") return (PFN_vkVoidFunction)&fake_idle;
  if (s == "vkQueueSubmit") return (PFN_vkVoidFunction)&fake_submit;
  return nullptr;
}

int main()
{
  namespace ph = aurora::webgpu::present_hold;
  const auto get = (PFN_vkGetInstanceProcAddr)aurora_present_hold_install((void*)&fake_proc);
  const auto present = (PFN_vkQueuePresentKHR)get(nullptr, "vkQueuePresentKHR");
  const auto acquire = (PFN_vkAcquireNextImageKHR)get(nullptr, "vkAcquireNextImageKHR");
  const auto destroy = (PFN_vkDestroySwapchainKHR)get(nullptr, "vkDestroySwapchainKHR");
  const auto create = (PFN_vkCreateSwapchainKHR)get(nullptr, "vkCreateSwapchainKHR");
  const auto idle = (PFN_vkDeviceWaitIdle)get(nullptr, "vkDeviceWaitIdle");
  const auto submit = (PFN_vkQueueSubmit)get(nullptr, "vkQueueSubmit");
  int bad = 0;
  const auto show = [&](uint32_t image, bool hold, VkSwapchainKHR chain) {
    VkSemaphore sem = VK_NULL_HANDLE;
    const VkPresentInfoKHR i{.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, .waitSemaphoreCount = 1, .pWaitSemaphores = &sem,
                             .swapchainCount = 1, .pSwapchains = &chain, .pImageIndices = &image};
    ph::g_holdNext = hold;
    return present(nullptr, &i);
  };
  const auto check = [&](const char* what, bool ok, const char* order) {
    if (!ok || calls != order || ph::held())
    {
      std::printf("FAIL %s: calls %s(expected %s)\n", what, calls.c_str(), order);
      ++bad;
    }
    else
      std::printf("ok   %s\n", what);
    calls.clear();
  };
  VkSwapchainKHR out{};
  const VkSwapchainCreateInfoKHR info{};
  uint32_t image = 0;

  bool ok = show(1, false, handle(1)) == VK_SUCCESS;
  check("not marked: at once", ok, "P1 ");
  ok = show(2, true, handle(1)) == VK_SUCCESS && ph::held() && calls.empty();
  submit(nullptr, 0, nullptr, VK_NULL_HANDLE);
  ph::flush();
  check("held until after the next submit", ok, "S P2 ");
  show(3, true, handle(1)), show(4, false, handle(1));
  check("before the next present", true, "P3 P4 ");
  show(5, true, handle(1)), acquire(nullptr, handle(1), 0, VK_NULL_HANDLE, VK_NULL_HANDLE, &image);
  check("before an acquire", true, "P5 A ");
  show(6, true, handle(1)), idle(nullptr);
  check("before a wait for the device", true, "P6 I ");
  show(7, true, handle(1)), destroy(nullptr, handle(1), nullptr);
  check("before its swapchain goes", true, "P7 D ");

  show(8, true, handle(1)), next_present = VK_ERROR_OUT_OF_DATE_KHR, ph::flush();
  ok = show(9, false, handle(1)) == VK_ERROR_OUT_OF_DATE_KHR && show(10, false, handle(1)) == VK_SUCCESS;
  check("a failure is told once, same swapchain", ok, "P8 P10 ");
  show(11, true, handle(1)), next_present = VK_ERROR_SURFACE_LOST_KHR, ph::flush();
  create(nullptr, &info, nullptr, &out);
  ok = show(12, false, handle(2)) == VK_SUCCESS;
  check("a lost surface doesn't reach a new swapchain", ok, "P11 C P12 ");
  show(13, true, handle(2)), next_present = VK_ERROR_SURFACE_LOST_KHR;
  destroy(nullptr, handle(2), nullptr);
  ok = show(14, false, handle(3)) == VK_SUCCESS;
  check("nor when it fails as its swapchain goes", ok, "P13 D P14 ");
  show(15, true, handle(3)), destroy(nullptr, handle(2), nullptr);
  ok = ph::held();
  ph::flush();
  check("an old swapchain's end leaves a held present of the new one", ok, "D P15 ");
  std::printf("%s\n", bad ? "FAILED" : "all passed");
  return bad != 0;
}
