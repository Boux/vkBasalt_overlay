#pragma once

namespace vkBasalt
{
    // Gives a copied text to the programs that paste it, until something else is copied.
    // It's only used on its own thread, so it can wait for answers.
    class ClipboardOffer
    {
    public:
        virtual ~ClipboardOffer() = default;

        // Something can be read from it when a program wants the text
        virtual int getConnection() const = 0;

        // Returns false when it isn't needed anymore or doesn't work
        virtual bool update() = 0;
    };
} // namespace vkBasalt
