/*
    SPDX-FileCopyrightText: 2011-2013 Daniel Vrátil <dvratil@redhat.com>
    SPDX-FileCopyrightText: 2020 Igor Pobiko <igor.poboiko@gmail.com>
    SPDX-FileCopyrightText: 2022-2023 Claudio Cambra <claudio.cambra@kde.org>

    SPDX-License-Identifier: GPL-3.0-or-later
*/

#include "personhandler.h"
#include "googleresource.h"
#include "googlesettings.h"
#include "peopleconversionjob.h"

#include "googlepeople_debug.h"

#include <Akonadi/CollectionModifyJob>
#include <Akonadi/EntityDisplayAttribute>
#include <Akonadi/ItemFetchJob>
#include <Akonadi/ItemFetchScope>
#include <Akonadi/LinkJob>
#include <Akonadi/VectorHelper>

#include <KContacts/Addressee>
#include <KContacts/Picture>

#include <QJsonObject>
#include <kgapicore_export.h>

#include <KGAPI/Account>
#include <KGAPI/People/ContactGroup>
#include <KGAPI/People/ContactGroupCreateJob>
#include <KGAPI/People/ContactGroupDeleteJob>
#include <KGAPI/People/ContactGroupFetchJob>
#include <KGAPI/People/ContactGroupMembership>
#include <KGAPI/People/ContactGroupModifyJob>
#include <KGAPI/People/Membership>
#include <KGAPI/People/PersonCreateJob>
#include <KGAPI/People/PersonDeleteJob>
#include <KGAPI/People/PersonFetchJob>
#include <KGAPI/People/PersonMetadata>
#include <KGAPI/People/PersonModifyJob>
#include <KGAPI/People/PersonPhotoDeleteJob>
#include <KGAPI/People/PersonPhotoUpdateJob>
#include <KGAPI/People/Photo>

using namespace KGAPI2;
using namespace Akonadi;

namespace
{
constexpr auto myContactsResourceName = "contactGroups/myContacts";
constexpr auto otherContactsResourceName = "contactGroups/otherContacts";
}

QString PersonHandler::mimeType()
{
    return addresseeMimeType();
}

QString PersonHandler::addresseeMimeType()
{
    return KContacts::Addressee::mimeType();
}

bool PersonHandler::canPerformTask(const Item &item)
{
    return GenericHandler::canPerformTask<KContacts::Addressee>(item);
}

bool PersonHandler::canPerformTask(const Item::List &items)
{
    return GenericHandler::canPerformTask<KContacts::Addressee>(items);
}

Collection PersonHandler::collectionFromContactGroup(const People::ContactGroupPtr &group)
{
    Collection collection;
    collection.setContentMimeTypes({addresseeMimeType()});
    collection.setName(group->name());
    collection.setRemoteId(group->resourceName());
    collection.setRemoteRevision(group->etag());

    const auto isSystemGroup = group->groupType() == People::ContactGroup::GroupType::SYSTEM_CONTACT_GROUP;
    auto realName = group->formattedName();
    if (isSystemGroup) {
        if (realName.contains(QLatin1StringView("Coworkers"))) {
            realName = i18nc("Name of a group of contacts", "Coworkers");
        } else if (realName.contains(QLatin1StringView("Friends"))) {
            realName = i18nc("Name of a group of contacts", "Friends");
        } else if (realName.contains(QLatin1StringView("Family"))) {
            realName = i18nc("Name of a group of contacts", "Family");
        } else if (realName.contains(QLatin1StringView("My Contacts"))) {
            realName = i18nc("Name of a group of contacts", "My Contacts");
        }
    }

    // "My Contacts" is the only one not virtual
    if (group->resourceName() == QString::fromUtf8(myContactsResourceName)) {
        collection.setRights(Collection::CanCreateItem | Collection::CanChangeItem | Collection::CanDeleteItem);
    } else {
        collection.setRights(Collection::CanLinkItem | Collection::CanUnlinkItem | Collection::CanChangeItem);
        collection.setVirtual(true);
        if (!isSystemGroup) {
            collection.setRights(collection.rights() | Collection::CanChangeCollection | Collection::CanDeleteCollection);
        }
    }

    auto attr = collection.attribute<EntityDisplayAttribute>(Collection::AddIfMissing);
    attr->setDisplayName(realName);
    attr->setIconName(QStringLiteral("view-pim-contacts"));

    return collection;
}

void PersonHandler::retrieveCollections(const Collection &rootCollection)
{
    m_iface->emitStatus(AgentBase::Running, i18nc("@info:status", "Retrieving contacts groups"));
    qCDebug(GOOGLE_PEOPLE_LOG) << "Retrieving contacts groups...";
    m_collections.clear();

    // Set up Google's special "Other contacts" contacts group
    Collection otherCollection;
    otherCollection.setContentMimeTypes({mimeType()});
    otherCollection.setName(i18n("Other Contacts"));
    otherCollection.setParentCollection(rootCollection);
    otherCollection.setRights(Collection::CanCreateItem | Collection::CanChangeItem | Collection::CanDeleteItem);
    otherCollection.setRemoteId(QString::fromUtf8(otherContactsResourceName));

    auto attr = otherCollection.attribute<EntityDisplayAttribute>(Collection::AddIfMissing);
    attr->setDisplayName(i18n("Other Contacts"));
    attr->setIconName(QStringLiteral("view-pim-contacts"));

    m_collections[QString::fromUtf8(otherContactsResourceName)] = otherCollection;

    auto job = new People::ContactGroupFetchJob(m_settings->accountPtr(), this);
    connect(job, &People::ContactGroupFetchJob::finished, this, [this, rootCollection, otherCollection](KGAPI2::Job *job) {
        if (!m_iface->handleError(job)) {
            return;
        }

        const auto objects = qobject_cast<People::ContactGroupFetchJob *>(job)->items();
        qCDebug(GOOGLE_PEOPLE_LOG) << objects.count() << "contact groups retrieved";

        Collection::List collections{otherCollection};
        collections.reserve(objects.count() + 1);

        std::transform(objects.cbegin(), objects.cend(), std::back_inserter(collections), [this, &rootCollection](const ObjectPtr &object) {
            const auto group = object.dynamicCast<People::ContactGroup>();
            qCDebug(GOOGLE_PEOPLE_LOG) << " -" << group->formattedName() << "(" << group->resourceName() << ")";

            auto collection = collectionFromContactGroup(group);
            collection.setParentCollection(rootCollection);

            m_collections[collection.remoteId()] = collection;
            return collection;
        });
        m_iface->collectionsRetrievedFromHandler(collections);
    });
}

void PersonHandler::retrieveItems(const Collection &collection)
{
    // Contacts are stored inside "My Contacts" and "Other Contacts" only
    if ((collection.remoteId() != QString::fromUtf8(otherContactsResourceName)) && (collection.remoteId() != QString::fromUtf8(myContactsResourceName))) {
        m_iface->itemsRetrievalDone();
        return;
    }

    m_iface->emitStatus(AgentBase::Running, i18nc("@info:status", "Retrieving contacts for group '%1'", collection.displayName()));
    qCDebug(GOOGLE_PEOPLE_LOG) << "Retrieving contacts for group" << collection.remoteId() << "...";

    const auto job = new People::PersonFetchJob(m_settings->accountPtr(), this);

    if (!collection.remoteRevision().isEmpty()) {
        job->setSyncToken(collection.remoteRevision());
    }

    connect(job, &People::PersonFetchJob::finished, this, &PersonHandler::slotItemsRetrieved);
}

void PersonHandler::slotItemsRetrieved(KGAPI2::Job *job)
{
    if (!m_iface->handleError(job)) {
        return;
    }

    auto collection = m_iface->currentCollection();

    Item::List changedItems, removedItems;
    QHash<QString, Item::List> groupsMap;

    auto fetchJob = qobject_cast<People::PersonFetchJob *>(job);
    const auto isIncremental = !fetchJob->syncToken().isEmpty();
    const auto objects = fetchJob->items();
    qCDebug(GOOGLE_PEOPLE_LOG) << "Retrieved" << objects.count() << "contacts";

    for (const ObjectPtr &object : objects) {
        const auto person = object.dynamicCast<People::Person>();
        const auto addressee = person->toKContactsAddressee();

        Item item;
        item.setMimeType(mimeType());
        item.setParentCollection(collection);
        item.setRemoteId(person->resourceName());
        item.setRemoteRevision(person->etag());
        item.setPayload<KContacts::Addressee>(addressee);

        if (person->metadata().deleted() || (collection.remoteId() == QString::fromUtf8(otherContactsResourceName) && !person->memberships().isEmpty())
            || (collection.remoteId() == QString::fromUtf8(myContactsResourceName) && person->memberships().isEmpty())) {
            qCDebug(GOOGLE_PEOPLE_LOG) << " - removed" << person->resourceName();
            removedItems << item;
        } else {
            qCDebug(GOOGLE_PEOPLE_LOG) << " - changed" << person->resourceName();
            changedItems << item;
        }

        const auto memberships = person->memberships();
        for (const auto &membership : memberships) {
            // We don't link contacts to "My Contacts"
            const auto contactGroupResourceName = membership.contactGroupMembership().contactGroupResourceName();
            if (contactGroupResourceName != QString::fromUtf8(myContactsResourceName)) {
                groupsMap[contactGroupResourceName] << item;
            }
        }
    }

    if (isIncremental) {
        m_iface->itemsRetrievedIncremental(changedItems, removedItems);
    } else {
        m_iface->itemsRetrieved(changedItems);
    }

    for (auto iter = groupsMap.constBegin(); iter != groupsMap.constEnd(); ++iter) {
        new LinkJob(m_collections[iter.key()], iter.value(), this);
    }
    // TODO: unlink if the group was removed!

    collection.setRemoteRevision(fetchJob->receivedSyncToken());
    new CollectionModifyJob(collection, this);

    emitReadyStatus();
}

void PersonHandler::slotPersonCreateJobFinished(KGAPI2::Job *job)
{
    if (!m_iface->handleError(job)) {
        return;
    }

    const auto personCreateJob = qobject_cast<People::PersonCreateJob *>(job);
    const auto createdPeople = personCreateJob->items();

    processUpdatedPeople(job, createdPeople);
}

void PersonHandler::slotKGAPIModifyJobFinished(KGAPI2::Job *job)
{
    if (!m_iface->handleError(job)) {
        return;
    }

    const auto personModifyJob = qobject_cast<ModifyJob *>(job);
    const auto modifiedPeople = personModifyJob->items();

    processUpdatedPeople(job, modifiedPeople);
}

void PersonHandler::processUpdatedPeople(KGAPI2::Job *job, const ObjectsList &updatedPeople)
{
    Q_ASSERT(job);
    if (updatedPeople.isEmpty()) {
        return;
    }

    if (job->property(ITEM_PROPERTY).canConvert<Akonadi::Item>()) {
        const auto originalItem = job->property(ITEM_PROPERTY).value<Akonadi::Item>();
        if (!originalItem.isValid()) {
            qCWarning(GOOGLE_PEOPLE_LOG) << "No valid item in received KGAPI job, can't update";
            return;
        }

        const auto person = updatedPeople.first().dynamicCast<People::Person>();
        updatePersonItem(originalItem, person);
        emitReadyStatus();

    } else if (job->property(ITEMS_PROPERTY).canConvert<Akonadi::Item::List>()) {
        auto items = job->property(ITEMS_PROPERTY).value<Item::List>();
        for (auto &item : items) {
            auto match = std::find_if(updatedPeople.cbegin(), updatedPeople.cend(), [&item](const ObjectPtr &object) {
                return object.staticCast<People::Person>()->resourceName() == item.remoteId();
            });
            if (match == updatedPeople.cend()) {
                m_iface->cancelTask(i18n("Invalid contact received from Google."));
                return;
            }
            item.setRemoteRevision((*match).staticCast<People::Person>()->etag());
        }
        m_iface->itemsChangesCommitted(items);
        emitReadyStatus();

    } else {
        qCWarning(GOOGLE_PEOPLE_LOG) << "Finished job not carrying actionable item property, cannot update.";
    }
}

void PersonHandler::updatePersonItem(const Akonadi::Item &originalItem, const People::PersonPtr &person)
{
    if (person.isNull()) {
        qCWarning(GOOGLE_PEOPLE_LOG) << "Received null person ptr, can't update";
        return;
    } else if (!originalItem.isValid() || !originalItem.hasPayload<KContacts::Addressee>()) {
        qCWarning(GOOGLE_PEOPLE_LOG) << "No valid item in received KGAPI job, can't update";
        return;
    }

    const auto personResourceName = person->resourceName();
    if (personResourceName.isEmpty()) {
        qCWarning(GOOGLE_PEOPLE_LOG) << "Received person with no resource name, can't update";
        return;
    }

    if (m_pendingPeoplePhotoUpdate.contains(personResourceName)) {
        qCDebug(GOOGLE_PEOPLE_LOG) << "Received updated person response from photo update." << personResourceName;
        m_pendingPeoplePhotoUpdate.remove(personResourceName);
    } else if (const auto originalAddressee = originalItem.payload<KContacts::Addressee>();
               !originalAddressee.photo().isEmpty() && !originalAddressee.photo().rawData().isEmpty()) {
        qCDebug(GOOGLE_PEOPLE_LOG) << "Person to update requires a photo update. Sending off photo update job." << personResourceName;

        m_pendingPeoplePhotoUpdate.insert(personResourceName);
        const auto addresseePicture = originalAddressee.photo();
        const auto pictureRawData = originalAddressee.photo().rawData();
        auto job = new People::PersonPhotoUpdateJob(personResourceName, pictureRawData, m_settings->accountPtr(), this);
        job->setProperty(ITEM_PROPERTY, QVariant::fromValue(originalItem));
        connect(job, &People::PersonPhotoUpdateJob::finished, this, &PersonHandler::slotKGAPIModifyJobFinished);
    } else if (originalAddressee.photo().isEmpty() && !person->photos().isEmpty()) {
        qCDebug(GOOGLE_PEOPLE_LOG) << "Person to update needs photo deleted. Sending off photo delete job." << personResourceName;

        m_pendingPeoplePhotoUpdate.insert(personResourceName);
        auto job = new People::PersonPhotoDeleteJob(personResourceName, m_settings->accountPtr(), this);
        job->setProperty(ITEM_PROPERTY, QVariant::fromValue(originalItem));
        connect(job, &People::PersonPhotoUpdateJob::finished, this, &PersonHandler::slotKGAPIModifyJobFinished);
    }

    Item newItem = originalItem;
    qCDebug(GOOGLE_PEOPLE_LOG) << "Person" << personResourceName << "updated";

    newItem.setRemoteId(personResourceName);
    newItem.setRemoteRevision(person->etag());
    m_iface->itemChangeCommitted(newItem);
}

void PersonHandler::itemAdded(const Item &item, const Collection &collection)
{
    m_iface->emitStatus(AgentBase::Running, i18nc("@info:status", "Adding contact to group '%1'", collection.displayName()));
    const auto addressee = item.payload<KContacts::Addressee>();
    const auto person = People::Person::fromKContactsAddressee(addressee);

    qCDebug(GOOGLE_PEOPLE_LOG) << "Creating people";

    People::ContactGroupMembership contactGroupMembership;
    contactGroupMembership.setContactGroupResourceName(QString::fromUtf8(myContactsResourceName));

    People::Membership membership;
    membership.setContactGroupMembership(contactGroupMembership);
    person->setMemberships({membership});

    auto job = new People::PersonCreateJob(person, m_settings->accountPtr(), this);
    job->setProperty(ITEM_PROPERTY, QVariant::fromValue(item));
    connect(job, &People::PersonCreateJob::finished, this, &PersonHandler::slotPersonCreateJobFinished);
}

void PersonHandler::sendModifyJob(const Akonadi::Item::List &items, const People::PersonList &people)
{
    auto job = new People::PersonModifyJob(people, m_settings->accountPtr(), this);
    job->setUpdatePersonFields({QStringLiteral("memberships")});
    job->setProperty(ITEMS_PROPERTY, QVariant::fromValue(items));
    connect(job, &People::PersonModifyJob::finished, this, &PersonHandler::slotKGAPIModifyJobFinished);
}

void PersonHandler::itemChanged(const Item &item, const QSet<QByteArray> & /*partIdentifiers*/)
{
    m_iface->emitStatus(AgentBase::Running, i18nc("@info:status", "Changing contact"));
    auto fetch = new People::PersonFetchJob(item.remoteId(), m_settings->accountPtr(), this);
    connect(fetch, &People::PersonFetchJob::finished, this, [this, item, fetch]() {
        if (!m_iface->handleError(fetch)) {
            return;
        }
        const auto person = fetch->items().value(0).dynamicCast<People::Person>();
        if (!person || person->resourceName() != item.remoteId() || person->metadata().deleted()) {
            m_iface->cancelTask(i18n("Invalid contact received from Google."));
            return;
        }
        if (!item.remoteRevision().isEmpty() && item.remoteRevision() != person->etag()) {
            m_iface->cancelTask(i18n("The contact has changed on Google. Synchronize your contacts before editing it again."));
            return;
        }

        // Compare only fields that can round-trip through KContacts. Google replaces every field in the mask.
        const auto contact = item.payload<KContacts::Addressee>();
        const auto before = People::Person::fromKContactsAddressee(person->toKContactsAddressee())->toJSON().toObject();
        const auto after = People::Person::fromKContactsAddressee(contact)->toJSON().toObject();
        auto fields = before.keys() + after.keys();
        fields.removeDuplicates();
        fields.removeIf([&](const QString &field) {
            return before.value(field) == after.value(field);
        });
        if (fields.isEmpty()) {
            updatePersonItem(item, person);
            emitReadyStatus();
            return;
        }

        person->setFromKContactsAddressee(contact);
        auto job = new People::PersonModifyJob(person, m_settings->accountPtr(), this);
        job->setUpdatePersonFields(fields);
        job->setProperty(ITEM_PROPERTY, QVariant::fromValue(item));
        connect(job, &People::PersonModifyJob::finished, this, &PersonHandler::slotKGAPIModifyJobFinished);
    });
}

void PersonHandler::itemsRemoved(const Item::List &items)
{
    m_iface->emitStatus(AgentBase::Running, i18ncp("@info:status", "Removing %1 contact", "Removing %1 contacts", items.count()));
    QStringList peopleResourceNames;
    peopleResourceNames.reserve(items.count());
    std::transform(items.cbegin(), items.cend(), std::back_inserter(peopleResourceNames), [](const Item &item) {
        return item.remoteId();
    });
    qCInfo(GOOGLE_PEOPLE_LOG) << "Removing people" << peopleResourceNames;
    auto job = new People::PersonDeleteJob(peopleResourceNames, m_settings->accountPtr(), this);
    job->setProperty(ITEMS_PROPERTY, QVariant::fromValue(items));
    connect(job, &People::PersonDeleteJob::finished, this, &PersonHandler::slotGenericJobFinished);
}

void PersonHandler::itemsMoved(const Item::List &items, const Collection &collectionSource, const Collection &collectionDestination)
{
    const auto sourceRemoteId = collectionSource.remoteId();
    const auto destinationRemoteId = collectionDestination.remoteId();
    qCDebug(GOOGLE_PEOPLE_LOG) << "Moving people from" << sourceRemoteId << "to" << destinationRemoteId;

    if (!(((sourceRemoteId == QString::fromUtf8(myContactsResourceName)) && (destinationRemoteId == QString::fromUtf8(otherContactsResourceName)))
          || ((sourceRemoteId == QString::fromUtf8(otherContactsResourceName)) && (destinationRemoteId == QString::fromUtf8(myContactsResourceName))))) {
        m_iface->cancelTask(i18n("Invalid source or destination collection"));
        return;
    }

    m_iface->emitStatus(AgentBase::Running,
                        i18ncp("@info:status",
                               "Moving %1 contact from group '%2' to '%3'",
                               "Moving %1 contacts from group '%2' to '%3'",
                               items.count(),
                               sourceRemoteId,
                               destinationRemoteId));

    const auto job = new PeopleConversionJob(items, this);
    job->setReparentCollectionRemoteId(destinationRemoteId);
    connect(job, &PeopleConversionJob::finished, this, [this, items, job] {
        sendModifyJob(items, job->people());
        job->deleteLater();
    });
    job->start();
}

void PersonHandler::itemsLinked(const Akonadi::Item::List &items, const Akonadi::Collection &collection)
{
    m_iface->emitStatus(AgentBase::Running, i18ncp("@info:status", "Linking %1 contact", "Linking %1 contacts", items.count()));
    qCDebug(GOOGLE_PEOPLE_LOG) << "Linking" << items.count() << "contacts to group" << collection.remoteId();

    const auto job = new PeopleConversionJob(items, this);
    job->setNewLinkedCollectionRemoteId(collection.remoteId());
    connect(job, &PeopleConversionJob::finished, this, [this, items, job] {
        sendModifyJob(items, job->people());
        job->deleteLater();
    });
    job->start();
}

void PersonHandler::itemsUnlinked(const Akonadi::Item::List &items, const Akonadi::Collection &collection)
{
    m_iface->emitStatus(AgentBase::Running, i18ncp("@info:status", "Unlinking %1 contact", "Unlinking %1 contacts", items.count()));
    qCDebug(GOOGLE_PEOPLE_LOG) << "Unlinking" << items.count() << "contacts to group" << collection.remoteId();

    const auto job = new PeopleConversionJob(items, this);
    job->setLinkedCollectionToRemoveRemoteId(collection.remoteId());
    connect(job, &PeopleConversionJob::finished, this, [this, items, job] {
        sendModifyJob(items, job->people());
        job->deleteLater();
    });
    job->start();
}

void PersonHandler::updateContactGroupCollection(const Collection &collection, const People::ContactGroupPtr &contactGroup)
{
    if (contactGroup.isNull()) {
        qCWarning(GOOGLE_PEOPLE_LOG) << "Received null contact group ptr, can't update";
        return;
    } else if (!collection.isValid()) {
        qCWarning(GOOGLE_PEOPLE_LOG) << "No valid collection in received KGAPI job, can't update";
        return;
    }

    auto newCollection = collectionFromContactGroup(contactGroup);
    newCollection.setId(collection.id());

    qCDebug(GOOGLE_PEOPLE_LOG) << "Contact group updated:" << contactGroup->resourceName() << contactGroup->name();

    m_collections[newCollection.remoteId()] = newCollection;
    m_iface->collectionChangeCommitted(newCollection);
}

void PersonHandler::collectionAdded(const Collection &collection, const Collection & /*parent*/)
{
    m_iface->emitStatus(AgentBase::Running, i18nc("@info:status", "Creating new contact group '%1'", collection.displayName()));
    qCDebug(GOOGLE_PEOPLE_LOG) << "Adding contact group" << collection.displayName();
    People::ContactGroupPtr group(new People::ContactGroup);
    group->setName(collection.name());

    auto job = new People::ContactGroupCreateJob(group, m_settings->accountPtr(), this);
    connect(job, &People::ContactGroupCreateJob::finished, this, [this, collection](KGAPI2::Job *job) {
        if (!m_iface->handleError(job)) {
            return;
        }

        const auto createJob = qobject_cast<People::ContactGroupCreateJob *>(job);
        const auto group = createJob->items().constFirst().dynamicCast<People::ContactGroup>();

        updateContactGroupCollection(collection, group);
        emitReadyStatus();
    });
}

void PersonHandler::collectionChanged(const Collection &collection)
{
    m_iface->emitStatus(AgentBase::Running, i18nc("@info:status", "Changing contact group '%1'", collection.displayName()));
    qCDebug(GOOGLE_PEOPLE_LOG) << "Changing contact group" << collection.remoteId();

    People::ContactGroupPtr group(new People::ContactGroup());
    group->setResourceName(collection.remoteId());
    group->setEtag(collection.remoteRevision());
    group->setName(collection.displayName());

    auto job = new People::ContactGroupModifyJob(group, m_settings->accountPtr(), this);
    job->setProperty(COLLECTION_PROPERTY, QVariant::fromValue(collection));
    connect(job, &People::ContactGroupModifyJob::finished, this, [this, collection](KGAPI2::Job *job) {
        if (!m_iface->handleError(job)) {
            return;
        }

        const auto modifyJob = qobject_cast<People::ContactGroupModifyJob *>(job);
        const auto group = modifyJob->items().constFirst().dynamicCast<People::ContactGroup>();

        updateContactGroupCollection(collection, group);
        emitReadyStatus();
    });
}

void PersonHandler::collectionRemoved(const Collection &collection)
{
    m_iface->emitStatus(AgentBase::Running, i18nc("@info:status", "Removing contact group '%1'", collection.displayName()));
    qCDebug(GOOGLE_PEOPLE_LOG) << "Removing contact group" << collection.remoteId();
    auto job = new People::ContactGroupDeleteJob(collection.remoteId(), m_settings->accountPtr(), this);
    job->setProperty(COLLECTION_PROPERTY, QVariant::fromValue(collection));
    connect(job, &People::ContactGroupDeleteJob::finished, this, &PersonHandler::slotGenericJobFinished);
}

#include "moc_personhandler.cpp"
