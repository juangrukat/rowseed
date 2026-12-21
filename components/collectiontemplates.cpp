#include "collectiontemplates.h"
#include "collectionpreferences.h"
#include <QCoreApplication>

using F = MetadataEngine::FieldType;

QVector<CollectionTemplate> builtInTemplates()
{
    return {
        {
            "Home Inventory",
            "Track household items, purchase value, quantity, automatic total value, warranty, and photos.",
            "inventory_2",
            {
                {"Item", F::TextType, "markEmpty:1;", "noEmpty:1;", {}, QRect(0, 0, 2, 1)},
                {"Category", F::ComboboxType, "items:Electronics,Furniture,Appliances,Tools,Other;colorCoded:1;", {}, {}, QRect(2, 0, 1, 1)},
                {"Room", F::TextType, {}, {}, {}, QRect(0, 1, 1, 1)},
                {"Purchase Date", F::DateType, {}, {}, {}, QRect(1, 1, 1, 1)},
                {"Unit Value", F::NumericType, "displayMode:currency;currencySymbol:$;precision:2;", {}, {}, QRect(2, 1, 1, 1)},
                {"Quantity", F::NumericType, "displayMode:decimal;precision:0;", "defaultValue:1;", {}, QRect(0, 2, 1, 1)},
                {"Total Value", F::TextType, "calc:1;formula:[Unit Value] * [Quantity];", {}, {}, QRect(1, 2, 1, 1)},
                {"Warranty", F::CheckboxType, {}, {}, {}, QRect(2, 2, 1, 1)},
                {"Photos", F::FilesType, "gallery:1;", {}, {}, QRect(0, 3, 2, 2)},
                {"Notes", F::TextType, {}, {}, {}, QRect(2, 3, 1, 2)}
            }
        },
        {
            "Contacts",
            "Personal and business contacts with phone, email, website, map address, tags, and portrait.",
            "contacts",
            {
                {"Full Name", F::TextType, "markEmpty:1;", "noEmpty:1;", {}, QRect(0, 0, 2, 1)},
                {"Photo", F::ImageType, {}, {}, {}, QRect(2, 0, 1, 2)},
                {"Company", F::TextType, {}, {}, {}, QRect(0, 1, 1, 1)},
                {"Role", F::TextType, {}, {}, {}, QRect(1, 1, 1, 1)},
                {"Phone", F::TextType, "phone:1;", {}, {}, QRect(0, 2, 1, 1)},
                {"Email", F::EmailTextType, {}, {}, {}, QRect(1, 2, 1, 1)},
                {"Website", F::URLTextType, {}, {}, {}, QRect(2, 2, 1, 1)},
                {"Address", F::TextType, "location:1;", {}, {}, QRect(0, 3, 2, 1)},
                {"Tags", F::ComboboxType, "items:Family,Friends,Work,VIP;multiSelect:1;colorCoded:1;", {}, {}, QRect(2, 3, 1, 1)},
                {"Notes", F::TextType, "markdown:1;", {}, {}, QRect(0, 4, 3, 2)}
            }
        },
        {
            "Movies & TV",
            "Catalog films and shows with poster art, genre tags, watched toggle, star rating, and review.",
            "movie",
            {
                {"Title", F::TextType, "markEmpty:1;", "noEmpty:1;", {}, QRect(0, 0, 2, 1)},
                {"Poster", F::ImageType, {}, {}, {}, QRect(2, 0, 1, 3)},
                {"Director", F::TextType, {}, {}, {}, QRect(0, 1, 1, 1)},
                {"Year", F::NumericType, "displayMode:decimal;precision:0;", {}, {}, QRect(1, 1, 1, 1)},
                {"Genres", F::ComboboxType, "items:Action,Comedy,Drama,Sci-Fi,Documentary,Thriller,Animation;multiSelect:1;colorCoded:1;", {}, {}, QRect(0, 2, 1, 1)},
                {"Watched", F::CheckboxType, {}, {}, {}, QRect(1, 2, 1, 1)},
                {"Rating", F::ProgressType, "rating:1;max:5;", {}, {}, QRect(0, 3, 2, 1)},
                {"Trailer / Clips", F::FilesType, "video:1;", {}, {}, QRect(2, 3, 1, 2)},
                {"Review", F::TextType, "markdown:1;", {}, {}, QRect(0, 4, 2, 2)}
            }
        },
        {
            "Book Library",
            "Track books you own or want to read with reading status, progress bar, rating, and notes.",
            "menu_book",
            {
                {"Title", F::TextType, "markEmpty:1;", "noEmpty:1;", {}, QRect(0, 0, 2, 1)},
                {"Cover", F::ImageType, {}, {}, {}, QRect(2, 0, 1, 3)},
                {"Author", F::TextType, {}, {}, {}, QRect(0, 1, 1, 1)},
                {"Status", F::ComboboxType, "items:To Read,Reading,Finished,Abandoned;colorCoded:1;", {}, {}, QRect(1, 1, 1, 1)},
                {"Rating", F::ProgressType, "rating:1;max:5;", {}, {}, QRect(0, 2, 2, 1)},
                {"Progress", F::ProgressType, "max:100;", {}, {}, QRect(0, 3, 2, 1)},
                {"Notes", F::TextType, "markdown:1;", {}, {}, QRect(0, 4, 3, 2)}
            }
        },
        {
            "Recipes",
            "Save favorite recipes with photo gallery, prep/cook times, star rating, and Markdown instructions.",
            "restaurant",
            {
                {"Dish Name", F::TextType, "markEmpty:1;", "noEmpty:1;", {}, QRect(0, 0, 2, 1)},
                {"Category", F::ComboboxType, "items:Breakfast,Lunch,Dinner,Dessert,Snack,Drink;colorCoded:1;", {}, {}, QRect(2, 0, 1, 1)},
                {"Prep (min)", F::NumericType, "displayMode:decimal;precision:0;", {}, {}, QRect(0, 1, 1, 1)},
                {"Cook (min)", F::NumericType, "displayMode:decimal;precision:0;", {}, {}, QRect(1, 1, 1, 1)},
                {"Total (min)", F::TextType, "calc:1;formula:[Prep (min)] + [Cook (min)];", {}, {}, QRect(2, 1, 1, 1)},
                {"Rating", F::ProgressType, "rating:1;max:5;", {}, {}, QRect(0, 2, 2, 1)},
                {"Source URL", F::URLTextType, {}, {}, {}, QRect(2, 2, 1, 1)},
                {"Photos", F::FilesType, "gallery:1;", {}, {}, QRect(0, 3, 1, 2)},
                {"Ingredients & Steps", F::TextType, "markdown:1;", {}, {}, QRect(1, 3, 2, 2)}
            }
        },
        {
            "Expense Tracker",
            "Log expenses with currency amounts, categories, payment method, reimbursable flag, and receipts.",
            "receipt_long",
            {
                {"Description", F::TextType, "markEmpty:1;", "noEmpty:1;", {}, QRect(0, 0, 2, 1)},
                {"Date", F::DateType, {}, {}, {}, QRect(2, 0, 1, 1)},
                {"Category", F::ComboboxType, "items:Groceries,Dining,Travel,Utilities,Software,Other;colorCoded:1;", {}, {}, QRect(0, 1, 1, 1)},
                {"Amount", F::NumericType, "displayMode:currency;currencySymbol:$;precision:2;markNegative:1;", {}, {}, QRect(1, 1, 1, 1)},
                {"Payment Method", F::ComboboxType, "items:Card,Cash,Bank Transfer;", {}, {}, QRect(2, 1, 1, 1)},
                {"Reimbursable", F::CheckboxType, {}, {}, {}, QRect(0, 2, 1, 1)},
                {"Receipt", F::ImageType, {}, {}, {}, QRect(1, 2, 1, 2)},
                {"Notes", F::TextType, {}, {}, {}, QRect(2, 2, 1, 2)}
            }
        },
        {
            "Projects & Tasks",
            "Organize tasks with color-coded priorities, statuses, due date reminders, and progress tracking.",
            "check_circle",
            {
                {"Task", F::TextType, "markEmpty:1;", "noEmpty:1;", {}, QRect(0, 0, 2, 1)},
                {"Priority", F::ComboboxType, "items:Low,Medium,High,Urgent;colorCoded:1;", {}, {}, QRect(2, 0, 1, 1)},
                {"Status", F::ComboboxType, "items:To Do,In Progress,Blocked,Done;colorCoded:1;", {}, {}, QRect(0, 1, 1, 1)},
                {"Due Date", F::DateType, {}, {}, {}, QRect(1, 1, 1, 1)},
                {"Assignee", F::TextType, {}, {}, {}, QRect(2, 1, 1, 1)},
                {"Progress", F::ProgressType, "max:100;", {}, {}, QRect(0, 2, 2, 1)},
                {"Attachments", F::FilesType, {}, {}, {}, QRect(2, 2, 1, 2)},
                {"Details", F::TextType, "markdown:1;", {}, {}, QRect(0, 3, 2, 2)}
            }
        },
        {
            "Vehicle Maintenance",
            "Track car/bike servicing, mileage, costs, service shop locations, and receipts.",
            "directions_car",
            {
                {"Service", F::TextType, "markEmpty:1;", "noEmpty:1;", {}, QRect(0, 0, 2, 1)},
                {"Vehicle", F::TextType, {}, {}, {}, QRect(2, 0, 1, 1)},
                {"Date", F::DateType, {}, {}, {}, QRect(0, 1, 1, 1)},
                {"Mileage", F::NumericType, "displayMode:decimal;precision:0;", {}, {}, QRect(1, 1, 1, 1)},
                {"Cost", F::NumericType, "displayMode:currency;currencySymbol:$;precision:2;", {}, {}, QRect(2, 1, 1, 1)},
                {"Shop Location", F::TextType, "location:1;", {}, {}, QRect(0, 2, 2, 1)},
                {"Next Due", F::DateType, {}, {}, {}, QRect(2, 2, 1, 1)},
                {"Receipts", F::FilesType, "gallery:1;", {}, {}, QRect(0, 3, 1, 2)},
                {"Notes", F::TextType, {}, {}, {}, QRect(1, 3, 2, 2)}
            }
        },
        {
            "Visual Library",
            "Collect images, documents, links and ideas. Browse cards, tag items and rate your favorites.",
            "collections",
            {
                {"Title", F::TextType, {}, {}, {}, QRect(0, 0, 2, 1)},
                {"Favorite", F::CheckboxType, {}, {}, {}, QRect(2, 0, 1, 1)},
                {"Tags", F::TextType, "tags:1;", {}, {}, QRect(0, 1, 2, 1)},
                {"Rating", F::ProgressType, "rating:1;max:5;", {}, {}, QRect(2, 1, 1, 1)},
                {"Source", F::URLTextType, {}, {}, {}, QRect(0, 2, 3, 1)},
                {"Preview", F::FilesType, "gallery:1;", {}, {}, QRect(0, 3, 2, 3)},
                {"Files", F::FilesType, {}, {}, {}, QRect(2, 3, 1, 3)},
                {"Notes", F::TextType, "markdown:1;", {}, {}, QRect(0, 6, 3, 2)},
                {"Colors", F::TextType, "color:1;", {}, {}, QRect(0, 8, 3, 1)}
            }
        }
    };
}

int createFromTemplate(const CollectionTemplate &tpl, const QString &name, bool &shortcutsSaved)
{
    const int id = MetadataEngine::getInstance().createCollection(name, tpl.fields);
    if (id > 0) {
        shortcutsSaved = CollectionPreferences::save(id, "form", "icon",
                                              {{"kind", "material"}, {"value", tpl.iconName}});
        if (tpl.name == "Visual Library") {
            auto &meta = MetadataEngine::getInstance();
            shortcutsSaved &= CollectionPreferences::save(id, "library", "fields",
                    {{"title", meta.stableFieldId(id, 1)},
                     {"favorite", meta.stableFieldId(id, 2)},
                     {"tags", meta.stableFieldId(id, 3)},
                     {"source", meta.stableFieldId(id, 5)},
                     {"notes", meta.stableFieldId(id, 8)},
                     {"preview", meta.stableFieldId(id, 6)},
                     {"files", meta.stableFieldId(id, 7)}});
            auto addView = [&](const QString &name, const QString &icon, const QString &query) {
                shortcutsSaved &= CollectionPreferences::save(id, "search", name, {
                    {"query", query}, {"mode", 2}, {"sort", 0}, {"descending", true},
                    {"icon", QJsonObject{{"kind", "material"}, {"value", icon}}}});
            };
            addView(QCoreApplication::translate("TemplateDialog", "All items"), "grid_view", {});
            addView(QCoreApplication::translate("TemplateDialog", "Favorites"), "favorite", R"(smart:{"match":"AND","rules":[{"col":2,"op":"eq","val":"1"}]})");
            addView(QCoreApplication::translate("TemplateDialog", "Untagged"), "label_off", R"(smart:{"match":"AND","rules":[{"col":3,"op":"empty"}]})");
            addView(QCoreApplication::translate("TemplateDialog", "Top rated"), "star", R"(smart:{"match":"AND","rules":[{"col":4,"op":"gte","val":"4"}]})");
        }
    }
    return id;
}
