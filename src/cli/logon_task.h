#pragma once

// A scheduled task that starts YASB when the user logs on. Both functions need administrator rights and print what they
// did.
namespace logontask {
bool create();
bool remove();
} // namespace logontask
