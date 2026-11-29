// Fill out your copyright notice in the Description page of Project Settings.

#include "SGrimVaultCharacterWindow.h"

#include "Framework/Application/SlateApplication.h"
#include "GrimVaultCharacter.h"
#include "GrimVaultInventoryComponent.h"
#include "GrimVaultPlayerController.h"
#include "GrimVaultStatsComponent.h"
#include "SGrimVaultStatsPanel.h"
#include "Styling/AppStyle.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SUniformGridPanel.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	constexpr float WindowWidth = 1100.0f;
	constexpr float WindowHeight = 640.0f;

	constexpr float EquipSlotWidth = 270.0f;
	constexpr float EquipSlotHeight = 52.0f;
	constexpr float BackpackCellWidth = 70.0f;
	constexpr float BackpackCellHeight = 46.0f;

	const FLinearColor HeaderColor(0.95f, 0.78f, 0.35f);
	const FLinearColor DimColor(0.6f, 0.6f, 0.6f);
	const FLinearColor SelectedTabColor(0.55f, 0.4f, 0.12f);

	/** The slots in the order the equipment view lists them (two columns). */
	const EGrimVaultEquipSlot EquipLayout[] = {
		EGrimVaultEquipSlot::Helm, EGrimVaultEquipSlot::Amulet,
		EGrimVaultEquipSlot::Chest, EGrimVaultEquipSlot::Gloves,
		EGrimVaultEquipSlot::Ring1, EGrimVaultEquipSlot::Ring2,
		EGrimVaultEquipSlot::Boots,
	};
}

void SGrimVaultCharacterWindow::Construct(const FArguments& InArgs)
{
	Hero = InArgs._Hero;
	Tab = InArgs._Tab;
	OnClose = InArgs._OnClose;
	OnOpenConsole = InArgs._OnOpenConsole;

	// Key prompts follow the last input device the player used.
	const TWeakObjectPtr<AGrimVaultCharacter> WeakOwner = Hero;
	const auto IsPad = [WeakOwner]()
	{
		const AGrimVaultCharacter* Owner = WeakOwner.Get();
		const AGrimVaultPlayerController* Controller = Owner ? Cast<AGrimVaultPlayerController>(Owner->GetController()) : nullptr;
		return Controller && Controller->IsUsingGamepad();
	};

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.55f))
		[
			SNew(SBox)
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(SBox)
				.WidthOverride(WindowWidth)
				.HeightOverride(WindowHeight)
				[
					SNew(SBorder)
					.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
					.BorderBackgroundColor(FLinearColor(0.04f, 0.04f, 0.055f, 0.97f))
					.Padding(16.0f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(0.0f, 0.0f, 0.0f, 10.0f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(0.0f, 0.0f, 8.0f, 0.0f)
							[
								MakeTabButton(TAttribute<FText>::CreateLambda([IsPad]()
								{
									return FText::FromString(IsPad() ? TEXT("Character  [LB]") : TEXT("Character  [C]"));
								}), EGrimVaultCharacterTab::Sheet, TabKeyBase)
							]
							+ SHorizontalBox::Slot().AutoWidth()
							[
								MakeTabButton(TAttribute<FText>::CreateLambda([IsPad]()
								{
									return FText::FromString(IsPad() ? TEXT("Equipment  [RB]") : TEXT("Equipment  [I]"));
								}), EGrimVaultCharacterTab::Equipment, TabKeyBase + 1)
							]
							+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).HAlign(HAlign_Right)
							[
								SNew(STextBlock)
								.Text_Lambda([IsPad]()
								{
									return FText::FromString(IsPad()
										? TEXT("B close   LB / RB switch tab   A select")
										: TEXT("Esc close   C / I switch tab   Click select"));
								})
								.ColorAndOpacity(FSlateColor(DimColor))
							]
						]
						+ SVerticalBox::Slot()
						.FillHeight(1.0f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot()
							.FillWidth(0.58f)
							.Padding(0.0f, 0.0f, 16.0f, 0.0f)
							[
								SAssignNew(Content, SBox)
							]
							+ SHorizontalBox::Slot()
							.FillWidth(0.42f)
							[
								SNew(SGrimVaultStatsPanel).Hero(Hero)
							]
						]
					]
				]
			]
		]
	];

	RebuildContent();
}

void SGrimVaultCharacterWindow::SetTab(EGrimVaultCharacterTab NewTab)
{
	Tab = NewTab;
	RebuildContent();
	FocusKey(Tab == EGrimVaultCharacterTab::Sheet ? AttributeKeyBase : EquipKeyBase);
}

FReply SGrimVaultCharacterWindow::OnPreviewKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();

	if (Key == EKeys::Tilde)
	{
		if (!InKeyEvent.IsRepeat())
		{
			OnOpenConsole.ExecuteIfBound();
		}
		return FReply::Handled();
	}

	const bool bClose = Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Gamepad_Special_Right;
	const bool bSheet = Key == EKeys::C || Key == EKeys::Gamepad_LeftShoulder;
	const bool bEquipment = Key == EKeys::I || Key == EKeys::Gamepad_RightShoulder;
	if (!bClose && !bSheet && !bEquipment && Key != EKeys::Tab)
	{
		return SCompoundWidget::OnPreviewKeyDown(MyGeometry, InKeyEvent);
	}
	if (InKeyEvent.IsRepeat())
	{
		return FReply::Handled();
	}

	if (bClose)
	{
		OnClose.ExecuteIfBound();
		return FReply::Handled();
	}

	const EGrimVaultCharacterTab Wanted = Key == EKeys::Tab
		? (Tab == EGrimVaultCharacterTab::Sheet ? EGrimVaultCharacterTab::Equipment : EGrimVaultCharacterTab::Sheet)
		: (bSheet ? EGrimVaultCharacterTab::Sheet : EGrimVaultCharacterTab::Equipment);

	// The key of the tab already shown closes the window; the shoulder buttons only switch.
	if (Wanted == Tab && (Key == EKeys::C || Key == EKeys::I))
	{
		OnClose.ExecuteIfBound();
	}
	else
	{
		SetTab(Wanted);
	}
	return FReply::Handled();
}

void SGrimVaultCharacterWindow::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);

	const AGrimVaultCharacter* Character = Hero.Get();
	const UGrimVaultInventoryComponent* Inventory = Character ? Character->GetInventory() : nullptr;
	if (Inventory && Inventory->GetRevision() != BuiltRevision)
	{
		const int32 Focused = GetFocusedKey();
		RebuildContent();
		if (Focused != INDEX_NONE)
		{
			FocusKey(Focused);
		}
	}
}

void SGrimVaultCharacterWindow::RebuildContent()
{
	for (auto It = Buttons.CreateIterator(); It; ++It)
	{
		if (It.Key() < TabKeyBase)
		{
			It.RemoveCurrent();
		}
	}

	const AGrimVaultCharacter* Character = Hero.Get();
	const UGrimVaultInventoryComponent* Inventory = Character ? Character->GetInventory() : nullptr;
	BuiltRevision = Inventory ? Inventory->GetRevision() : 0;

	Content->SetContent(Tab == EGrimVaultCharacterTab::Sheet ? BuildSheet() : BuildEquipment());
}

TSharedRef<SWidget> SGrimVaultCharacterWindow::BuildSheet()
{
	const TWeakObjectPtr<AGrimVaultCharacter> WeakHero = Hero;
	auto Stats = [WeakHero]() -> const UGrimVaultStatsComponent* { return WeakHero.IsValid() ? WeakHero->GetStats() : nullptr; };

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("Character")))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 20))
			.ColorAndOpacity(FSlateColor(HeaderColor))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
			.Text_Lambda([Stats]()
			{
				const UGrimVaultStatsComponent* S = Stats();
				return FText::FromString(S ? FString::Printf(TEXT("Level %d"), S->GetLevel()) : FString());
			})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 12.0f)
		[
			SNew(STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
			.ColorAndOpacity_Lambda([Stats]()
			{
				const UGrimVaultStatsComponent* S = Stats();
				return FSlateColor(S && S->GetUnspentPoints() > 0 ? HeaderColor : DimColor);
			})
			.Text_Lambda([Stats]()
			{
				const UGrimVaultStatsComponent* S = Stats();
				return FText::FromString(S ? FString::Printf(TEXT("Unspent points: %d"), S->GetUnspentPoints()) : FString());
			})
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
		[
			MakeAttributeRow(TEXT("Strength"), EGrimVaultStat::Strength, AttributeKeyBase)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
		[
			MakeAttributeRow(TEXT("Dexterity"), EGrimVaultStat::Dexterity, AttributeKeyBase + 1)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
		[
			MakeAttributeRow(TEXT("Magic"), EGrimVaultStat::Magic, AttributeKeyBase + 2)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f)
		[
			MakeAttributeRow(TEXT("Vitality"), EGrimVaultStat::Vitality, AttributeKeyBase + 3)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 14.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock)
			.AutoWrapText(true)
			.ColorAndOpacity(FSlateColor(DimColor))
			.Text(FText::FromString(TEXT(
				"Strength: damage and crit multiplier.\n"
				"Dexterity: crit chance, attack and move speed, dodge cooldown.\n"
				"Magic: mana, mana regen and spell power.\n"
				"Vitality: life, life regen, armor and fire resist.")))
		];
}

TSharedRef<SWidget> SGrimVaultCharacterWindow::MakeAttributeRow(const FString& Label, EGrimVaultStat Stat, int32 Key)
{
	const TWeakObjectPtr<AGrimVaultCharacter> WeakHero = Hero;

	TSharedPtr<SButton> Button;
	TSharedRef<SWidget> Row = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
		[
			SNew(STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
			.Text(FText::FromString(Label))
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 14.0f, 0.0f)
		[
			SNew(STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
			.Text_Lambda([WeakHero, Stat]()
			{
				const UGrimVaultStatsComponent* S = WeakHero.IsValid() ? WeakHero->GetStats() : nullptr;
				return FText::FromString(S ? FString::Printf(TEXT("%.0f"), S->GetAttribute(Stat)) : FString());
			})
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SBox).WidthOverride(40.0f)
			[
				SAssignNew(Button, SButton)
				.HAlign(HAlign_Center)
				.IsEnabled_Lambda([WeakHero]()
				{
					const UGrimVaultStatsComponent* S = WeakHero.IsValid() ? WeakHero->GetStats() : nullptr;
					return S && S->GetUnspentPoints() > 0;
				})
				.OnClicked_Lambda([WeakHero, Stat]()
				{
					if (WeakHero.IsValid())
					{
						WeakHero->GetStats()->AllocatePoint(Stat);
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("+"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
				]
			]
		];

	Buttons.Add(Key, Button);
	return Row;
}

TSharedRef<SWidget> SGrimVaultCharacterWindow::BuildEquipment()
{
	const TWeakObjectPtr<AGrimVaultCharacter> WeakHero = Hero;
	const AGrimVaultCharacter* Character = Hero.Get();
	const UGrimVaultInventoryComponent* Inventory = Character ? Character->GetInventory() : nullptr;

	TSharedRef<SUniformGridPanel> Worn = SNew(SUniformGridPanel).SlotPadding(FMargin(2.0f));
	TSharedRef<SUniformGridPanel> Pack = SNew(SUniformGridPanel).SlotPadding(FMargin(2.0f));

	if (Inventory)
	{
		int32 Index = 0;
		for (const EGrimVaultEquipSlot Slot : EquipLayout)
		{
			const FGrimVaultItem& Item = Inventory->GetEquipped(Slot);
			const FString Title = Item.IsValid()
				? FString::Printf(TEXT("%s: %s"), *FGrimVaultItem::SlotName(Slot), *Item.Name)
				: FString::Printf(TEXT("%s: -"), *FGrimVaultItem::SlotName(Slot));
			Worn->AddSlot(Index % 2, Index / 2)
			[
				MakeItemButton(EquipKeyBase + static_cast<int32>(Slot), Title, Item.DescribeModifiers().Replace(TEXT("\n"), TEXT(", ")),
					Item.IsValid() ? FString::Printf(TEXT("%s\n%s\n(click to unequip)"), *Item.Name, *Item.DescribeModifiers()) : FString(),
					EquipSlotWidth, EquipSlotHeight,
					FOnClicked::CreateLambda([WeakHero, Slot]()
					{
						if (WeakHero.IsValid())
						{
							WeakHero->GetInventory()->Unequip(Slot);
						}
						return FReply::Handled();
					}))
			];
			++Index;
		}

		for (int32 Cell = 0; Cell < UGrimVaultInventoryComponent::BackpackSize; ++Cell)
		{
			const FGrimVaultItem& Item = Inventory->GetBackpackItem(Cell);
			Pack->AddSlot(Cell % UGrimVaultInventoryComponent::BackpackColumns, Cell / UGrimVaultInventoryComponent::BackpackColumns)
			[
				MakeItemButton(Cell, Item.Name, FString(),
					Item.IsValid() ? FString::Printf(TEXT("%s (%s)\n%s\n(click to equip)"), *Item.Name, *FGrimVaultItem::SlotName(Item.Slot), *Item.DescribeModifiers()) : FString(),
					BackpackCellWidth, BackpackCellHeight,
					FOnClicked::CreateLambda([WeakHero, Cell]()
					{
						if (WeakHero.IsValid())
						{
							WeakHero->GetInventory()->EquipFromBackpack(Cell);
						}
						return FReply::Handled();
					}))
			];
		}
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("Equipment")))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 20))
			.ColorAndOpacity(FSlateColor(HeaderColor))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 8.0f, 0.0f, 0.0f)
		[
			Worn
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 14.0f, 0.0f, 4.0f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("Backpack")))
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
			.ColorAndOpacity(FSlateColor(HeaderColor))
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			Pack
		];
}

TSharedRef<SWidget> SGrimVaultCharacterWindow::MakeItemButton(int32 Key, const FString& Title, const FString& Subtitle, const FString& Tooltip, float Width, float Height, FOnClicked OnClicked)
{
	TSharedPtr<SButton> Button;
	TSharedRef<SWidget> Result =
		SNew(SBox)
		.WidthOverride(Width)
		.HeightOverride(Height)
		[
			SAssignNew(Button, SButton)
			.OnClicked(OnClicked)
			.ToolTipText(FText::FromString(Tooltip))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(Title))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", Subtitle.IsEmpty() ? 9 : 11))
					.AutoWrapText(true)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(Subtitle))
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
					.ColorAndOpacity(FSlateColor(DimColor))
					.AutoWrapText(true)
				]
			]
		];

	Buttons.Add(Key, Button);
	return Result;
}

TSharedRef<SWidget> SGrimVaultCharacterWindow::MakeTabButton(const TAttribute<FText>& Label, EGrimVaultCharacterTab ForTab, int32 Key)
{
	TSharedPtr<SButton> Button;
	TSharedRef<SWidget> Result = SAssignNew(Button, SButton)
		.ButtonColorAndOpacity_Lambda([this, ForTab]() { return Tab == ForTab ? SelectedTabColor : FLinearColor::White; })
		.OnClicked_Lambda([this, ForTab]()
		{
			if (Tab != ForTab)
			{
				SetTab(ForTab);
			}
			return FReply::Handled();
		})
		[
			SNew(STextBlock).Text(Label).Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
		];

	Buttons.Add(Key, Button);
	return Result;
}

int32 SGrimVaultCharacterWindow::GetFocusedKey() const
{
	for (const TPair<int32, TWeakPtr<SButton>>& Pair : Buttons)
	{
		const TSharedPtr<SButton> Button = Pair.Value.Pin();
		if (Button.IsValid() && Button->HasKeyboardFocus())
		{
			return Pair.Key;
		}
	}
	return INDEX_NONE;
}

void SGrimVaultCharacterWindow::FocusKey(int32 Key)
{
	TSharedPtr<SButton> Button;
	if (const TWeakPtr<SButton>* Found = Buttons.Find(Key))
	{
		Button = Found->Pin();
	}
	// A disabled button (no points left) cannot hold focus: fall back to the tab button.
	if (!Button.IsValid() || !Button->IsEnabled())
	{
		if (const TWeakPtr<SButton>* TabButton = Buttons.Find(TabKeyBase + (Tab == EGrimVaultCharacterTab::Sheet ? 0 : 1)))
		{
			Button = TabButton->Pin();
		}
	}
	if (Button.IsValid())
	{
		FSlateApplication::Get().SetKeyboardFocus(Button, EFocusCause::Navigation);
	}
}
