#pragma once

#include <cstdint>
#include <utility>
#include <type_traits>
#include <vector>
#include <memory>
#include <new>
#include <cassert>

#include "Logger.h"

// Array Lists will be used as soon as I start implementing dynamic octree/grid
// to optimize rendering of movable objects (in case it'll require optimization).
// For now, I've just added it here to remember it and to have it ready-to-use as I need it

template <typename T, uint32_t N>
class ArrayListElem
{

    template <typename, uint32_t> friend class ArrayLists;
    template <typename, uint32_t> friend class ArrayListView;

public:
    
    using ItemID = uint32_t;
    using Size = uint32_t;
    
    ArrayListElem() = default;
    ~ArrayListElem()
    {
        Clear();
    }
    
    ArrayListElem(const ArrayListElem&) = delete;
    ArrayListElem& operator=(const ArrayListElem&) = delete;
    
    ArrayListElem(ArrayListElem&& other) noexcept
    {
        m_count = other.m_count;
        m_nextElemIdx = other.m_nextElemIdx;
        m_prevElemIdx = other.m_prevElemIdx;
        m_rootElemIdx = other.m_rootElemIdx;
        
        for (uint32_t i = 0; i < m_count; i++)
        {
            new (Data() + i) T(std::move(*(other.Data() + i)));
            std::destroy_at(other.Data() + i);
        }
        
        other.m_nextElemIdx = other.m_prevElemIdx = other.m_rootElemIdx = UINT32_MAX;
        other.m_count = 0;
    }
    ArrayListElem& operator=(ArrayListElem&& other) noexcept
    {
        if (&other != this)
        {
            Clear();
            
            m_count = other.m_count;
            m_nextElemIdx = other.m_nextElemIdx;
            m_prevElemIdx = other.m_prevElemIdx;
            m_rootElemIdx = other.m_rootElemIdx;
        
            for (uint32_t i = 0; i < m_count; i++)
            {
                new (Data() + i) T(std::move(*(other.Data() + i)));
                std::destroy_at(other.Data() + i);
            }
        
            other.m_nextElemIdx = other.m_prevElemIdx = other.m_rootElemIdx = UINT32_MAX;
            other.m_count = 0;
        }
        return *this;
    }
    
    ArrayListElem(uint32_t nextElemIdx, uint32_t prevElemIdx, uint32_t rootElemIdx)
        : m_nextElemIdx(nextElemIdx), m_prevElemIdx(prevElemIdx), m_rootElemIdx(rootElemIdx)
    {}
    
    template<typename ... TArgs>
    bool Push(TArgs&&... args)
    {
        if (m_count < N)
        {
            new (Data() + m_count) T(std::forward<TArgs>(args)...);
            m_count++;
            return true;
        }
        return false;
    }
    
    void RemoveReplaced(ItemID i)
    {
        if (i >= m_count)
        {
            return;
        }
        
        std::destroy_at(Data() + i);
        if (i != m_count - 1)
        { 
            T* first = Data();
            T* last = first + m_count - 1;
            new (first + i) T(std::move(*last));
            std::destroy_at(last);
        }
        m_count--;
    }
    
    void RemoveReplaced(ItemID i, T&& replaceItem)
    {
        if (i >= m_count)
        {
            return;
        }
        
        std::destroy_at(Data() + i);
        new (Data() + i) T(std::move(replaceItem));
    }
    
    void Clear()
    {
        T* first = Data();
        for (ItemID i = 0; i < m_count; i++)
        {
            std::destroy_at(first + i);
        }
        m_count = 0;
    }
    
    bool IsEmpty() const
    {
        return m_count == 0;
    }
    
    T& Get(ItemID itemID)
    {
        assert(itemID < m_count);
        return Data()[itemID];
    }
    const T& Get(ItemID itemID) const
    {
        assert(itemID < m_count);
        return Data()[itemID];
    }
    
private:
    
    T* Data() { return reinterpret_cast<T*>(m_items); }
    const T* Data() const { return reinterpret_cast<const T*>(m_items); }
    
    alignas(T) unsigned char m_items[N * sizeof(T)] = {};
    Size m_count = 0;
    
    uint32_t m_nextElemIdx = UINT32_MAX;
    uint32_t m_prevElemIdx = UINT32_MAX;
    uint32_t m_rootElemIdx = UINT32_MAX;
    
};

// Non-owning view over one list (a chain of ArrayListElem chunks linked by m_nextElemIdx).
// Holds a pointer to the chunk storage, not to the chunks, so it survives storage reallocation.
// Inserting into or removing from the viewed list invalidates its iterators.
template <typename T, uint32_t N>
class ArrayListView
{
    using Element = ArrayListElem<T, N>;
    using Storage = std::vector<Element>;

    static constexpr uint32_t INVALID_IDX = UINT32_MAX;

    template <bool IsConst>
    class Iterator
    {
        using StoragePtr = std::conditional_t<IsConst, const Storage*, Storage*>;

    public:

        using pointer = std::conditional_t<IsConst, const T*, T*>;
        using reference = std::conditional_t<IsConst, const T&, T&>;

        Iterator() = default;

        Iterator(StoragePtr storage, std::uint32_t elemIdx)
            : m_storage(storage), m_elemIdx(elemIdx)
        {}

        // iterator -> const_iterator
        operator Iterator<true>() const requires (!IsConst)
        {
            Iterator<true> it;
            it.m_storage = m_storage;
            it.m_elemIdx = m_elemIdx;
            it.m_itemIdx = m_itemIdx;
            return it;
        }

        reference operator*() const { return Items()[m_itemIdx]; }
        pointer operator->() const { return Items() + m_itemIdx; }

        Iterator& operator++()
        {
            if (++m_itemIdx >= CurrElem().m_count)
            {
                m_elemIdx = CurrElem().m_nextElemIdx;
                m_itemIdx = 0;
            }
            return *this;
        }

        Iterator operator++(int)
        {
            Iterator tmp = *this;
            ++*this;
            return tmp;
        }

        bool operator==(const Iterator& other) const
        {
            return m_elemIdx == other.m_elemIdx && m_itemIdx == other.m_itemIdx;
        }

    private:

        friend class Iterator<!IsConst>;

        auto& CurrElem() const { return (*m_storage)[m_elemIdx]; }

        pointer Items() const { return reinterpret_cast<pointer>(CurrElem().m_items); }

        StoragePtr m_storage = nullptr;
        std::uint32_t m_elemIdx = INVALID_IDX;
        std::uint32_t m_itemIdx = 0;
    };

public:

    using iterator = Iterator<false>;
    using const_iterator = Iterator<true>;

    ArrayListView() = default;

    ArrayListView(Storage& storage, std::uint32_t rootElemIdx)
        : m_storage(&storage), m_rootElemIdx(rootElemIdx)
    {}

    iterator begin()
    {
        if (IsRootEmpty())
        {
            return end();
        }
        return iterator(m_storage, m_rootElemIdx);
    }
    iterator end() { return iterator(); }

    const_iterator begin() const { return cbegin(); }
    const_iterator end() const { return cend(); }

    const_iterator cbegin() const
    {
        if (IsRootEmpty())
        {
            return cend();
        }
        return const_iterator(m_storage, m_rootElemIdx);
    }
    const_iterator cend() const { return const_iterator(); }

    bool IsEmpty() const { return IsRootEmpty(); }

private:

    // Only the root chunk is allowed to be empty: every other chunk must hold at least one item
    bool IsRootEmpty() const
    {
        return !m_storage || m_rootElemIdx == INVALID_IDX || (*m_storage)[m_rootElemIdx].IsEmpty();
    }

    Storage* m_storage = nullptr;
    std::uint32_t m_rootElemIdx = INVALID_IDX;
};


template <typename T, uint32_t N>
class ArrayLists
{
    using Element = ArrayListElem<T, N>;
    using ElementStorage = std::vector<Element>;

public:
    
    using View = ArrayListView<T, N>;
    using ListElemID = uint32_t;
    
    struct ItemID
    {
        ListElemID m_listElemIdx = UINT32_MAX;
        Element::ItemID m_itemIdx = UINT32_MAX;                                                 
                                                                                               
        bool IsValid() const { return m_listElemIdx != UINT32_MAX; }                             
        bool operator==(const ItemID&) const = default;  
    };
    
    T& Get(ItemID itemID)
    {
        assert(itemID.IsValid() && itemID.m_listElemIdx < m_elements.size());
        return m_elements[itemID.m_listElemIdx].Get(itemID.m_itemIdx);
    }
    
    const T& Get(ItemID itemID) const
    {
        assert(itemID.IsValid() && itemID.m_listElemIdx < m_elements.size());
        return m_elements[itemID.m_listElemIdx].Get(itemID.m_itemIdx);
    }
    
    ListElemID CreateList()
    {
        return AllocListElement();
    }
    
    void DestroyList(ListElemID listHandle)
    {
        ListElemID listElemID = m_elements[listHandle].m_rootElemIdx;
        Element* listElemPtr;
        do
        {
            listElemPtr = &m_elements[listElemID];
            listElemPtr->Clear();
            listElemID = listElemPtr->m_nextElemIdx;
        }
        while (listElemID != UINT32_MAX);
        
        listElemPtr->m_nextElemIdx = m_emptyElemID;
        m_emptyElemID = listElemPtr->m_rootElemIdx;
    }
    
    View ListView(ListElemID listElemID)
    {
        return View(m_elements, m_elements[listElemID].m_rootElemIdx);
    }
    
    template <typename ... TArgs>
    ItemID Push(ListElemID listHandle, TArgs&&... args)
    {
        ListElemID listElemID = m_elements[listHandle].m_rootElemIdx;
        listElemID = m_elements[listElemID].m_prevElemIdx;
        
        if (!m_elements[listElemID].Push(std::forward<TArgs>(args)...))
        {
            listElemID = AllocListElement(listHandle);
            m_elements[listElemID].Push(std::forward<TArgs>(args)...);
        }
        
        return ItemID{ listElemID, m_elements[listElemID].m_count - 1 };
    }
    
    std::pair<ItemID, ItemID> RemoveReplaced(ItemID itemID)
    {
        Element& holeElem = m_elements[itemID.m_listElemIdx];
        if (itemID.m_itemIdx >= holeElem.m_count)
        {
            LOG_ERROR("ArrayLists::RemoveReplaced: invalid ItemID");
            return {};
        }

        const ListElemID rootID = holeElem.m_rootElemIdx;
        const ListElemID tailID = m_elements[rootID].m_prevElemIdx;
        Element& tailElem = m_elements[tailID];
        const ItemID lastItem{ tailID, tailElem.m_count - 1 };
        
        std::pair<ItemID, ItemID> moved{};
        if (itemID == lastItem)
        {
            tailElem.RemoveReplaced(lastItem.m_itemIdx); // just drop the last item
        } 
        else
        {
            holeElem.RemoveReplaced(
                itemID.m_itemIdx, 
                std::move(tailElem.Get(lastItem.m_itemIdx))
                );
            tailElem.RemoveReplaced(lastItem.m_itemIdx);        // destroys the moved-from last item                                                                                         
            moved = { lastItem, itemID };
        }
        
        if (tailElem.IsEmpty() && tailID != rootID)
        {
            DestroyArray(tailID);
        }
        return moved;
    }
    
private:
    
    void DestroyArrayElement(ListElemID arrayID)
    {
        Element& listElem = m_elements[arrayID];
        if (arrayID == listElem.m_rootElemIdx)
        {
            LOG_ERROR("Unable to destroy list handle via DestroyArray. Use DestroyList instead");
            return;
        }
        
        Element& listElem_prev = m_elements[listElem.m_prevElemIdx];
        listElem_prev.m_nextElemIdx = listElem.m_nextElemIdx;
        
        if (listElem.m_nextElemIdx != UINT32_MAX) // check that current element is not a tail
        {
            Element& listElem_next = m_elements[listElem.m_nextElemIdx];
            listElem_next.m_prevElemIdx = listElem.m_prevElemIdx;
        }
        else // fix root element pointing to erased tail
        {
            Element& listElem_root = m_elements[listElem.m_rootElemIdx];
            listElem_root.m_prevElemIdx = listElem.m_prevElemIdx;
        }
        
        listElem.m_nextElemIdx = m_emptyElemID;
        m_emptyElemID = arrayID;
        listElem.Clear();
    }
    
    // Returns a fresh, empty element linked to null(UINT32_MAX).
    // New element is either integrated into existing list(listHandle), or create a new list with self as a root
    // Reuses a freed element if there is one, otherwise appends a new one.
    // Appending may reallocate m_elements: don't hold Element pointers/references across this call.
    ListElemID AllocListElement(ListElemID listHandle = UINT32_MAX)
    {
        
        ListElemID id;
        if (m_emptyElemID != UINT32_MAX)
        {
            // Pop from the free list (freed elements are chained through m_nextElemIdx)
            id = m_emptyElemID;
            m_emptyElemID = m_elements[id].m_nextElemIdx;
        }
        else
        {
            id = static_cast<ListElemID>(m_elements.size());
            m_elements.emplace_back();
        }

        Element& elem = m_elements[id];
        if (listHandle != UINT32_MAX) // insert element into existing list
        {
            ListElemID listElemID_begin = m_elements[listHandle].m_rootElemIdx;
            ListElemID listElemID_end = m_elements[listElemID_begin].m_prevElemIdx;
            
            Element& beginElem = m_elements[listElemID_begin];
            Element& endElem = m_elements[listElemID_end];
            
            elem.m_count = 0; // freed elements were Clear()'ed, their items are already destroyed
            elem.m_nextElemIdx = UINT32_MAX;
            elem.m_prevElemIdx = listElemID_end;
            elem.m_rootElemIdx = listElemID_begin;
            
            beginElem.m_prevElemIdx = id;
            endElem.m_nextElemIdx = id;
        }
        else // insert element as a root of a new list
        {
            elem.m_count = 0; // freed elements were Clear()'ed, their items are already destroyed
            elem.m_nextElemIdx = UINT32_MAX;
            elem.m_prevElemIdx = id;
            elem.m_rootElemIdx = id;
        }
        
        return id;
    }
    
    ElementStorage m_elements;
    ListElemID m_emptyElemID = UINT32_MAX;
    
};

